/* bookmarks.h — bookmark storage
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef BOOKMARKS_H
#define BOOKMARKS_H

#include <glib.h>

typedef struct {
	char *url;
	char *title;
} ToileBookmark;

void     bookmarks_init(void);
void     bookmarks_add(const char *url, const char *title);
void     bookmarks_remove(const char *url);
GList   *bookmarks_list(void);
gboolean bookmarks_take_changed(void);
void     bookmarks_shutdown(void);

#endif /* BOOKMARKS_H */
