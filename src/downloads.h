/* downloads.h — download manager
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef DOWNLOADS_H
#define DOWNLOADS_H

#include <glib.h>

typedef struct _ToileWindow ToileWindow;

typedef struct {
	char   *filename;
	char   *status;    /* "downloading", "done", "cancelled", "failed" */
	double  fraction;  /* 0..1 */
} ToileDownloadInfo;

void    downloads_init(ToileWindow *tw);
void    downloads_shutdown(void);
GList  *downloads_get_active(void);  /* returns list of ToileDownloadInfo*; caller frees with g_list_free_full(…, downloads_free_info) */
void    downloads_free_info(gpointer info);  /* GDestroyNotify for ToileDownloadInfo* */

#endif /* DOWNLOADS_H */
