/* adblock.c — simple domain blocklist
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <stdio.h>
#include <string.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "adblock.h"

static GHashTable *blocked  = NULL;  /* exact domain → NULL */
static char       *list_path = NULL;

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
		/* create empty file */
		char *dir = g_build_filename(g_get_home_dir(), ".config", "toile", NULL);
		g_mkdir_with_parents(dir, 0755);
		g_free(dir);
		f = fopen(path, "w");
		if (f)
			fclose(f);
		return;
	}
	char line[256];
	while (fgets(line, sizeof(line), f)) {
		char *s = g_strstrip(line);
		if (*s == '#' || *s == '\0')
			continue;
		g_hash_table_add(blocked, g_strdup(s));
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
	const char *end = strchr(start, '/');
	char *host = end ? g_strndup(start, end - start) : g_strdup(start);
	/* strip port */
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
	FILE *f = fopen(path, "w");
	if (!f) return;
	fprintf(f, "# Toile blocklist — one domain per line, # = comment\n");
	GHashTableIter it;
	gpointer key;
	g_hash_table_iter_init(&it, blocked);
	while (g_hash_table_iter_next(&it, &key, NULL))
		fprintf(f, "%s\n", (char *)key);
	fclose(f);
}

void adblock_add(const char *domain)
{
	if (!domain || !*domain) return;
	char *d = g_strstrip(g_strdup(domain));
	if (g_hash_table_add(blocked, d))
		persist();
	else
		g_free(d);
}

void adblock_remove(const char *domain)
{
	if (g_hash_table_remove(blocked, domain))
		persist();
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
