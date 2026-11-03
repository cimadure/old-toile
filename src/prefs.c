/* prefs.c — parse ~/.config/toile/toilerc (key=value)
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "prefs.h"
#include "config.h"

static void apply_key(ToilePrefs *p, const char *key, const char *val)
{
	if (strcmp(key, "home_url") == 0) {
		g_free(p->home_url);
		p->home_url = g_strdup(val);
	} else if (strcmp(key, "win_width") == 0) {
		p->win_width = atoi(val);
	} else if (strcmp(key, "win_height") == 0) {
		p->win_height = atoi(val);
	} else if (strcmp(key, "win_maximized") == 0) {
		p->win_maximized = atoi(val);
	} else if (strcmp(key, "search_url") == 0) {
		g_free(p->search_url);
		p->search_url = g_strdup(val);
	} else if (strcmp(key, "cookie_policy") == 0) {
		g_free(p->cookie_policy);
		p->cookie_policy = g_strdup(val);
	} else if (strcmp(key, "theme") == 0) {
		g_free(p->theme);
		p->theme = g_strdup(val);
	} else if (strcmp(key, "hw_accel") == 0) {
		g_free(p->hw_accel);
		p->hw_accel = g_strdup(val);
	} else {
		g_warning("prefs: unknown key '%s'", key);
	}
}

void prefs_load(ToilePrefs *p)
{
	p->home_url      = g_strdup(HOME_URL);
	p->search_url    = g_strdup(SEARCH_URL);
	p->cookie_policy = g_strdup("same-origin");
	p->win_width     = WIN_WIDTH;
	p->win_height    = WIN_HEIGHT;
	p->theme         = g_strdup("dark");
	p->hw_accel      = g_strdup("on-demand");

	char *path = g_build_filename(g_get_home_dir(), ".config", "toile",
	                              "toilerc", NULL);
	FILE *f = fopen(path, "r");
	g_free(path);
	if (!f)
		return;

	char line[512];
	while (fgets(line, sizeof(line), f)) {
		char *s = g_strstrip(line);
		if (*s == '#' || *s == '\0')
			continue;
		char *eq = strchr(s, '=');
		if (!eq)
			continue;
		*eq = '\0';
		char *key = g_strstrip(s);
		char *val = g_strstrip(eq + 1);
		apply_key(p, key, val);
	}
	fclose(f);

	/* Migrate old compile-time default: if toilerc still has the previous
	 * home URL from before the toile://home homepage was introduced, reset
	 * it so the starting page loads correctly. */
	if (p->home_url && strcmp(p->home_url, "https://www.slitaz.org") == 0) {
		g_free(p->home_url);
		p->home_url = g_strdup(HOME_URL);
	}
}

void prefs_save(ToilePrefs *p)
{
	char *dir  = g_build_filename(g_get_home_dir(), ".config", "toile", NULL);
	g_mkdir_with_parents(dir, 0700);
	char *path = g_build_filename(dir, "toilerc", NULL);
	g_free(dir);

	FILE *f = fopen(path, "w");
	if (!f) {
		g_free(path);
		g_warning("prefs: cannot write toilerc");
		return;
	}
	/* home_url is a compile-time default (config.h); only write it when the
	 * user has explicitly changed it from the default so we don't persist
	 * stale URLs across version updates. */
	if (p->home_url && strcmp(p->home_url, HOME_URL) != 0)
		fprintf(f, "home_url = %s\n", p->home_url);
	if (p->search_url && strcmp(p->search_url, SEARCH_URL) != 0)
		fprintf(f, "search_url = %s\n", p->search_url);
	if (p->cookie_policy && strcmp(p->cookie_policy, "same-origin") != 0)
		fprintf(f, "cookie_policy = %s\n", p->cookie_policy);
	fprintf(f, "win_width = %d\n", p->win_width  ? p->win_width  : WIN_WIDTH);
	fprintf(f, "win_height = %d\n", p->win_height ? p->win_height : WIN_HEIGHT);
	if (p->win_maximized)
		fprintf(f, "win_maximized = 1\n");
	fprintf(f, "theme = %s\n", p->theme ? p->theme : "dark");
	if (p->hw_accel && strcmp(p->hw_accel, "on-demand") != 0)
		fprintf(f, "hw_accel = %s\n", p->hw_accel);
	fclose(f);
	chmod(path, 0600);
	g_free(path);
}

/* ── Debounced save (coalesces rapid theme toggles) ────────────── */

static guint prefs_save_id = 0;

static gboolean prefs_save_debounced(gpointer data)
{
	prefs_save_id = 0;
	prefs_save(data);
	return G_SOURCE_REMOVE;
}

void prefs_schedule_save(ToilePrefs *p)
{
	if (prefs_save_id)
		g_source_remove(prefs_save_id);
	prefs_save_id = g_timeout_add(200, prefs_save_debounced, p);
}

void prefs_free(ToilePrefs *p)
{
	g_free(p->home_url);
	g_free(p->search_url);
	g_free(p->cookie_policy);
	g_free(p->theme);
	g_free(p->hw_accel);
	p->home_url      = NULL;
	p->search_url    = NULL;
	p->cookie_policy = NULL;
	p->theme         = NULL;
	p->hw_accel      = NULL;
}
