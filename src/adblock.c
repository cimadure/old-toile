/* adblock.c — simple domain blocklist
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "adblock.h"

#define ADBLOCK_MAX 5000

/* Conservative default blocklist seeded on first run only. Pure ad/analytics
 * endpoints with very low site-breakage risk — these are the third-party
 * scripts that most often delay first paint on media-heavy pages. Users can
 * edit ~/.config/toile/blocklist or toile://blocklist freely afterwards. */
static const char *DEFAULT_BLOCKLIST[] = {
	"google-analytics.com",
	"googletagmanager.com",
	"doubleclick.net",
	"googlesyndication.com",
	"google-adservices.com",
	"adservice.google.com",
	"amazon-adsystem.com",
	"adnxs.com",
	"criteo.com",
	"taboola.com",
	"outbrain.com",
	"pubmatic.com",
	"rubiconproject.com",
	"scorecardresearch.com",
	"quantserve.com",
	NULL,
};

static GHashTable *blocked      = NULL;  /* exact domain → NULL */
static char       *list_path    = NULL;
static guint       adblock_flush_id = 0;
static gboolean    adblock_dirty    = FALSE;

static char *blocklist_path(void)
{
	if (!list_path)
		list_path = g_build_filename(g_get_home_dir(), ".config", "toile",
		                             "blocklist", NULL);
	return list_path;
}

void adblock_init(void)
{
	blocked = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

	const char *path = blocklist_path();
	FILE *f = fopen(path, "r");
	if (!f) {
		/* First run: seed the conservative default blocklist (in memory and
		 * on disk so the user can see and edit it). */
		char *dir = g_build_filename(g_get_home_dir(), ".config", "toile", NULL);
		g_mkdir_with_parents(dir, 0700);
		g_free(dir);
		f = fopen(path, "w");
		if (f) {
			fprintf(f, "# Toile blocklist — one domain per line, # = comment\n");
			for (int i = 0; DEFAULT_BLOCKLIST[i]; i++) {
				fprintf(f, "%s\n", DEFAULT_BLOCKLIST[i]);
				g_hash_table_add(blocked, g_strdup(DEFAULT_BLOCKLIST[i]));
			}
			fclose(f);
			chmod(path, 0600);
		}
		return;
	}
	char line[256];
	int count = 0;
	while (fgets(line, sizeof(line), f)) {
		char *s = g_strstrip(line);
		if (*s == '#' || *s == '\0')
			continue;
		if (count >= ADBLOCK_MAX) {
			g_warning("adblock: blocklist exceeds %d entries, truncating",
			          ADBLOCK_MAX);
			break;
		}
		g_hash_table_add(blocked, g_strdup(s));
		count++;
	}
	fclose(f);
}

gboolean adblock_should_block(const char *uri)
{
	if (!blocked || !uri)
		return FALSE;
	/* extract host from URI */
	const char *start = strstr(uri, "://");
	if (!start)
		return FALSE;
	start += 3;
	/* Authority ends at the first '/', '?' or '#' */
	gsize authlen = strcspn(start, "/?#");
	char *auth = g_strndup(start, authlen);
	/* Strip userinfo: the host is whatever follows the last '@'.
	 * Without this, "http://tracker.com@evil.com/" or even
	 * "http://x@tracker.com/" would dodge an exact blocklist match. */
	char *at = strrchr(auth, '@');
	char *host = g_ascii_strdown(at ? at + 1 : auth, -1);
	g_free(auth);
	/* strip port (domain blocklist; IPv6 literals are not handled) */
	char *colon = strchr(host, ':');
	if (colon) *colon = '\0';

	gboolean block = FALSE;
	/* exact match */
	if (g_hash_table_contains(blocked, host)) {
		block = TRUE;
	} else {
		/* wildcard: check if any blocked entry is a suffix: *.blocked.com */
		const char *dot = strchr(host, '.');
		while (dot && !block) {
			if (g_hash_table_contains(blocked, dot + 1))
				block = TRUE;
			dot = strchr(dot + 1, '.');
		}
	}
	g_free(host);
	return block;
}

static void persist(void)
{
	const char *path = blocklist_path();
	char *tmp = g_strdup_printf("%s.XXXXXX", path);
	int fd = g_mkstemp(tmp);
	if (fd < 0) {
		g_free(tmp);
		return;
	}
	FILE *f = fdopen(fd, "w");
	if (!f) {
		close(fd); g_unlink(tmp);
		g_free(tmp);
		return;
	}
	fprintf(f, "# Toile blocklist — one domain per line, # = comment\n");
	GHashTableIter it;
	gpointer key;
	g_hash_table_iter_init(&it, blocked);
	while (g_hash_table_iter_next(&it, &key, NULL))
		fprintf(f, "%s\n", (char *)key);
	fclose(f);
	chmod(tmp, 0600);
	g_rename(tmp, path);
	g_free(tmp);
}

static gboolean persist_idle(gpointer data)
{
	(void)data;
	adblock_flush_id = 0;
	adblock_dirty = FALSE;
	persist();
	return G_SOURCE_REMOVE;
}

static void schedule_persist(void)
{
	adblock_dirty = TRUE;
	if (!adblock_flush_id)
		adblock_flush_id = g_idle_add(persist_idle, NULL);
}

void adblock_add(const char *domain)
{
	if (!domain || !*domain) return;
	if (g_hash_table_size(blocked) >= ADBLOCK_MAX) {
		g_warning("adblock: blocklist full (%d entries), cannot add '%s'",
		          ADBLOCK_MAX, domain);
		return;
	}
	char *stripped = g_strstrip(g_strdup(domain));
	char *d = g_ascii_strdown(stripped, -1);
	g_free(stripped);
	if (g_hash_table_add(blocked, d))
		schedule_persist();
	else
		g_free(d);
}

void adblock_remove(const char *domain)
{
	if (g_hash_table_remove(blocked, domain))
		schedule_persist();
}

void adblock_shutdown(void)
{
	if (adblock_flush_id) {
		g_source_remove(adblock_flush_id);
		adblock_flush_id = 0;
	}
	if (adblock_dirty)
		persist();
	adblock_dirty = FALSE;
	g_hash_table_destroy(blocked);
	blocked = NULL;
	g_free(list_path);
	list_path = NULL;
}

/* Is `d` a plain domain (only chars that are safe in a regex/JSON rule)?
 * Rejecting anything else keeps a junk blocklist entry from producing an
 * invalid ruleset that fails to compile and disables blocking entirely. */
static gboolean is_plain_domain(const char *d)
{
	if (!d || !*d)
		return FALSE;
	for (const char *p = d; *p; p++) {
		if (!(g_ascii_isalnum(*p) || *p == '.' || *p == '-'))
			return FALSE;
	}
	return TRUE;
}

char *adblock_build_json_rules(void)
{
	if (!blocked || g_hash_table_size(blocked) == 0)
		return NULL;

	GString *json = g_string_new("[");
	GHashTableIter it;
	gpointer key;
	g_hash_table_iter_init(&it, blocked);
	gboolean first = TRUE;
	while (g_hash_table_iter_next(&it, &key, NULL)) {
		const char *d = key;
		if (!is_plain_domain(d))
			continue;
		/* Regex-escape the dots in the domain (JSON needs each backslash
		 * doubled, so a literal "\." is written "\\." in the JSON text). */
		GString *esc = g_string_new(NULL);
		for (const char *p = d; *p; p++) {
			if (*p == '.')
				g_string_append(esc, "\\\\.");
			else
				g_string_append_c(esc, *p);
		}
		if (!first)
			g_string_append_c(json, ',');
		first = FALSE;
		/* url-filter matches resource URLs whose host is the domain or any
		 * subdomain of it: scheme://(label.)*domain followed by :/?# */
		g_string_append_printf(json,
			"{\"trigger\":{\"url-filter\":"
			"\"^[^:]+://([a-z0-9-]+\\\\.)*%s[:/?#]\"},"
			"\"action\":{\"type\":\"block\"}}",
			esc->str);
		g_string_free(esc, TRUE);
	}
	g_string_append_c(json, ']');

	/* Every entry was junk → no rules → behave as empty */
	if (first) {
		g_string_free(json, TRUE);
		return NULL;
	}
	return g_string_free(json, FALSE);
}

/* Returns a newly-allocated GList of domain strings (do not free elements) */
GList *adblock_list(void)
{
	GList *l = NULL;
	GHashTableIter it;
	gpointer key;
	g_hash_table_iter_init(&it, blocked);
	while (g_hash_table_iter_next(&it, &key, NULL))
		l = g_list_prepend(l, key);
	return g_list_sort(l, (GCompareFunc)g_strcmp0);
}
