/* history.h — browsing history storage
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef HISTORY_H
#define HISTORY_H

#include <glib.h>

typedef struct {
	gint64 timestamp;
	char  *url;
	char  *title;
} ToileHistEntry;

void     history_init(void);
void     history_add(const char *url, const char *title);
GList   *history_search(const char *query, int max_results);
GList   *history_recent(int n);
gboolean history_take_changed(void);
void     history_clear(void);
void     history_shutdown(void);

#endif /* HISTORY_H */
