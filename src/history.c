/* history.c — browsing history (~/.config/toile/history)
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "history.h"

#define HISTORY_MAX 1000

static GList     *hist_list        = NULL; /* most recent first */
static char      *hist_path_cache  = NULL;
static GQueue    *hist_write_queue = NULL; /* pending lines, flushed on idle */
static guint      hist_flush_id    = 0;
static gboolean   hist_changed     = FALSE;
static gboolean   hist_pending_clear = FALSE;

static char *history_path(void)
{
	if (!hist_path_cache)
		hist_path_cache = g_build_filename(g_get_home_dir(), ".config",
		                                   "toile", "history", NULL);
	return hist_path_cache;
}

static void hist_flush(void)
{
	const char *path = history_path();
	char *dir = g_path_get_dirname(path);
	g_mkdir_with_parents(dir, 0700);
	g_free(dir);

	if (hist_pending_clear) {
		FILE *f = fopen(path, "w");
		if (f) {
			fclose(f);
			chmod(path, 0600);
		}
		hist_pending_clear = FALSE;
	}

	if (!hist_write_queue || g_queue_is_empty(hist_write_queue))
		return;

	/* Append-only: history lines are immutable, so we just append the queued
	 * entries instead of rewriting the whole file on every navigation. The
	 * file is bounded at startup (see history_init compaction). A torn append
	 * costs at most the last line — acceptable for history. */
	gboolean existed = g_file_test(path, G_FILE_TEST_EXISTS);
	FILE *f = fopen(path, "a");
	if (!f)
		return;
	if (!existed)
		chmod(path, 0600);

	char *line;
	while ((line = g_queue_pop_head(hist_write_queue))) {
		fputs(line, f);
		g_free(line);
	}
	fclose(f);
}

static gboolean hist_flush_idle(gpointer data)
{
	(void)data;
	hist_flush();
	hist_flush_id = 0;
	return G_SOURCE_REMOVE;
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
	gboolean trimmed = count > HISTORY_MAX;
	while (count > HISTORY_MAX) {
		GList *last = g_list_last(tmp);
		hist_entry_free(last->data);
		tmp = g_list_delete_link(tmp, last);
		count--;
	}
	hist_list = tmp;

	/* The on-disk file is append-only and never shrinks during a session, so
	 * if it had grown past the cap, compact it once here from the trimmed
	 * in-memory list (written oldest-first to match append order). */
	if (trimmed) {
		char *tmpf = g_strdup_printf("%s.XXXXXX", path);
		int fd = g_mkstemp(tmpf);
		if (fd >= 0) {
			FILE *out = fdopen(fd, "w");
			if (out) {
				for (GList *l = g_list_last(hist_list); l; l = l->prev) {
					ToileHistEntry *e = l->data;
					fprintf(out, "%" G_GINT64_FORMAT "\t%s\t%s\n",
					        e->timestamp, e->url, e->title);
				}
				fclose(out);
				chmod(tmpf, 0600);
				g_rename(tmpf, path);
			} else {
				close(fd);
				g_unlink(tmpf);
			}
		}
		g_free(tmpf);
	}
}

void history_add(const char *url, const char *title)
{
	if (!url || g_str_has_prefix(url, "about:") ||
	    g_str_has_prefix(url, "toile://"))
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

	hist_changed = TRUE;

	/* Queue write; flush on next idle turn to avoid blocking the main thread */
	if (!hist_write_queue)
		hist_write_queue = g_queue_new();
	g_queue_push_tail(hist_write_queue,
	                  g_strdup_printf("%" G_GINT64_FORMAT "\t%s\t%s\n",
	                                  e->timestamp, e->url, e->title));
	if (!hist_flush_id)
		hist_flush_id = g_idle_add(hist_flush_idle, NULL);
}

GList *history_search(const char *query, int max_results)
{
	GList *results = NULL;
	int count = 0;
	for (GList *l = hist_list; l && count < max_results; l = l->next) {
		ToileHistEntry *e = l->data;
		if (strstr(e->url, query) || strstr(e->title, query)) {
			results = g_list_prepend(results, e);
			count++;
		}
	}
	return g_list_reverse(results);
}

GList *history_recent(int n)
{
	GList *results = NULL;
	int count = 0;
	for (GList *l = hist_list; l && count < n; l = l->next) {
		results = g_list_prepend(results, l->data);
		count++;
	}
	return g_list_reverse(results);
}

gboolean history_take_changed(void)
{
	gboolean v = hist_changed;
	hist_changed = FALSE;
	return v;
}

void history_clear(void)
{
	g_list_free_full(hist_list, hist_entry_free);
	hist_list    = NULL;
	hist_changed = TRUE;

	/* Discard any pending writes */
	if (hist_write_queue) {
		g_queue_free_full(hist_write_queue, g_free);
		hist_write_queue = g_queue_new();
	}

	hist_pending_clear = TRUE;
	if (!hist_flush_id)
		hist_flush_id = g_idle_add(hist_flush_idle, NULL);
}

void history_shutdown(void)
{
	if (hist_flush_id) {
		g_source_remove(hist_flush_id);
		hist_flush_id = 0;
	}
	hist_pending_clear = FALSE;
	hist_flush();
	if (hist_write_queue) {
		g_queue_free_full(hist_write_queue, g_free);
		hist_write_queue = NULL;
	}
	g_list_free_full(hist_list, hist_entry_free);
	hist_list = NULL;
	g_free(hist_path_cache);
	hist_path_cache = NULL;
}
