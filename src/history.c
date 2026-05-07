/* history.c — browsing history (~/.config/toile/history)
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <stdio.h>
#include <string.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "history.h"

#define HISTORY_MAX 5000

static GList *hist_list = NULL; /* most recent first */
static char  *hist_path_cache = NULL;

static char *history_path(void)
{
	if (!hist_path_cache)
		hist_path_cache = g_build_filename(g_get_home_dir(), ".config",
		                                   "toile", "history", NULL);
	return hist_path_cache;
}

static void hist_entry_free(gpointer data)
{
	ToileHistEntry *e = data;
	g_free(e->url);
	g_free(e->title);
	g_free(e);
}

void history_init(void)
{
	const char *path = history_path();
	FILE *f = fopen(path, "r");
	if (!f)
		return;

	GList *tmp = NULL;
	char line[4096];
	while (fgets(line, sizeof(line), f)) {
		char *s = g_strstrip(line);
		if (*s == '\0')
			continue;
		/* Format: TIMESTAMP\tURL\tTitle */
		char *t1 = strchr(s, '\t');
		if (!t1)
			continue;
		*t1 = '\0';
		char *t2 = strchr(t1 + 1, '\t');
		ToileHistEntry *e = g_new0(ToileHistEntry, 1);
		e->timestamp = g_ascii_strtoll(s, NULL, 10);
		if (t2) {
			*t2      = '\0';
			e->url   = g_strdup(t1 + 1);
			e->title = g_strdup(t2 + 1);
		} else {
			e->url   = g_strdup(t1 + 1);
			e->title = g_strdup("");
		}
		tmp = g_list_prepend(tmp, e);
	}
	fclose(f);

	/* File is oldest-first; prepend gives us newest-first after reverse */
	tmp = g_list_reverse(tmp);

	/* Cap at HISTORY_MAX */
	int count = g_list_length(tmp);
	while (count > HISTORY_MAX) {
		GList *last = g_list_last(tmp);
		hist_entry_free(last->data);
		tmp = g_list_delete_link(tmp, last);
		count--;
	}
	hist_list = tmp;
}

void history_add(const char *url, const char *title)
{
	if (!url || g_str_has_prefix(url, "about:"))
		return;

	ToileHistEntry *e = g_new0(ToileHistEntry, 1);
	e->timestamp = g_get_real_time() / G_USEC_PER_SEC;
	e->url       = g_strdup(url);
	e->title     = g_strdup(title ? title : "");
	hist_list    = g_list_prepend(hist_list, e);

	/* Trim to max */
	int count = g_list_length(hist_list);
	while (count > HISTORY_MAX) {
		GList *last = g_list_last(hist_list);
		hist_entry_free(last->data);
		hist_list = g_list_delete_link(hist_list, last);
		count--;
	}

	/* Append to file */
	const char *path = history_path();
	char *dir = g_path_get_dirname(path);
	g_mkdir_with_parents(dir, 0755);
	g_free(dir);

	FILE *f = fopen(path, "a");
	if (f) {
		fprintf(f, "%" G_GINT64_FORMAT "\t%s\t%s\n",
		        e->timestamp, e->url, e->title);
		fclose(f);
	}
}

GList *history_search(const char *query, int max_results)
{
	GList *results = NULL;
	int count = 0;
	for (GList *l = hist_list; l && count < max_results; l = l->next) {
		ToileHistEntry *e = l->data;
		if (strstr(e->url, query) || strstr(e->title, query)) {
			results = g_list_append(results, e);
			count++;
		}
	}
	return results;
}

GList *history_recent(int n)
{
	GList *results = NULL;
	int count = 0;
	for (GList *l = hist_list; l && count < n; l = l->next) {
		results = g_list_append(results, l->data);
		count++;
	}
	return results;
}

void history_clear(void)
{
	g_list_free_full(hist_list, hist_entry_free);
	hist_list = NULL;
	const char *path = history_path();
	FILE *f = fopen(path, "w");
	if (f)
		fclose(f);
}

void history_shutdown(void)
{
	g_list_free_full(hist_list, hist_entry_free);
	hist_list = NULL;
	g_free(hist_path_cache);
	hist_path_cache = NULL;
}
