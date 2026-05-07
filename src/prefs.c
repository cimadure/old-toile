/* prefs.c — parse ~/.config/toile/toilerc (key=value)
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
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
	} else {
		g_warning("prefs: unknown key '%s'", key);
	}
}

void prefs_load(ToilePrefs *p)
{
	p->home_url   = g_strdup(HOME_URL);
	p->win_width  = WIN_WIDTH;
	p->win_height = WIN_HEIGHT;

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
}

void prefs_free(ToilePrefs *p)
{
	g_free(p->home_url);
	p->home_url = NULL;
}
