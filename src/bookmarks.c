/* bookmarks.c — bookmark storage (~/.config/toile/bookmarks)
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "bookmarks.h"

static GList    *bm_list     = NULL; /* GList of ToileBookmark* */
static gboolean  bm_changed  = FALSE; /* list changed since last popover open */
static guint     bm_flush_id = 0;

static char *bookmarks_path(void)
{
	return g_build_filename(g_get_home_dir(), ".config", "toile",
	                        "bookmarks", NULL);
}

static void bookmark_free(gpointer data)
{
	ToileBookmark *b = data;
	g_free(b->url);
	g_free(b->title);
	g_free(b);
}

static void bookmarks_flush(void)
{
	char *path = bookmarks_path();
	char *dir  = g_path_get_dirname(path);
	g_mkdir_with_parents(dir, 0700);
	g_free(dir);

	char *tmp = g_strdup_printf("%s.XXXXXX", path);
	int fd = g_mkstemp(tmp);
	if (fd < 0) {
		g_warning("bookmarks: cannot create temp file");
		g_free(tmp); g_free(path);
		return;
	}
	FILE *f = fdopen(fd, "w");
	if (!f) {
		close(fd); g_unlink(tmp);
		g_warning("bookmarks: cannot open temp file");
		g_free(tmp); g_free(path);
		return;
	}
	for (GList *l = bm_list; l; l = l->next) {
		ToileBookmark *b = l->data;
		fprintf(f, "%s\t%s\n", b->url, b->title ? b->title : "");
	}
	fclose(f);
	chmod(tmp, 0600);
	g_rename(tmp, path);
	g_free(tmp); g_free(path);
}

static gboolean bookmarks_flush_idle(gpointer data)
{
	(void)data;
	bookmarks_flush();
	bm_flush_id = 0;
	return G_SOURCE_REMOVE;
}

static void bookmarks_schedule_persist(void)
{
	if (!bm_flush_id)
		bm_flush_id = g_idle_add(bookmarks_flush_idle, NULL);
}

void bookmarks_init(void)
{
	char *path = bookmarks_path();
	FILE *f = fopen(path, "r");
	g_free(path);
	if (!f)
		return;

	char line[2048];
	while (fgets(line, sizeof(line), f)) {
		char *s = g_strstrip(line);
		if (*s == '\0')
			continue;
		char *tab = strchr(s, '\t');
		char *url, *title;
		if (tab) {
			*tab  = '\0';
			url   = g_strdup(s);
			title = g_strdup(tab + 1);
		} else {
			url   = g_strdup(s);
			title = g_strdup("");
		}
		ToileBookmark *b = g_new0(ToileBookmark, 1);
		b->url   = url;
		b->title = title;
		bm_list  = g_list_prepend(bm_list, b);
	}
	fclose(f);
	bm_list = g_list_reverse(bm_list);
}

void bookmarks_add(const char *url, const char *title)
{
	/* No duplicates */
	for (GList *l = bm_list; l; l = l->next) {
		ToileBookmark *b = l->data;
		if (strcmp(b->url, url) == 0)
			return;
	}
	ToileBookmark *b = g_new0(ToileBookmark, 1);
	b->url   = g_strdup(url);
	b->title = g_strdup(title ? title : "");
	bm_list    = g_list_prepend(bm_list, b);
	bm_changed = TRUE;
	bookmarks_schedule_persist();
}

void bookmarks_remove(const char *url)
{
	for (GList *l = bm_list; l; l = l->next) {
		ToileBookmark *b = l->data;
		if (strcmp(b->url, url) == 0) {
			bm_list = g_list_delete_link(bm_list, l);
			bookmark_free(b);
			bm_changed = TRUE;
			bookmarks_schedule_persist();
			return;
		}
	}
}

GList *bookmarks_list(void)
{
	return bm_list;
}

gboolean bookmarks_take_changed(void)
{
	gboolean v = bm_changed;
	bm_changed = FALSE;
	return v;
}

void bookmarks_shutdown(void)
{
	if (bm_flush_id) {
		g_source_remove(bm_flush_id);
		bm_flush_id = 0;
		bookmarks_flush();
	}
	g_list_free_full(bm_list, bookmark_free);
	bm_list = NULL;
}
