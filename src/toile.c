/* toile.c — main(), GTK/WebKit init
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <gtk/gtk.h>
#include "window.h"
#include "tabs.h"
#include "webview.h"
#include "bookmarks.h"
#include "history.h"
#include "adblock.h"
#include "downloads.h"

int main(int argc, char *argv[])
{
	gtk_init(&argc, &argv);

	bookmarks_init();
	history_init();
	adblock_init();
	webview_init();

	ToileWindow *tw = window_new();

	/* Optional: load URL from command line */
	if (argc >= 2) {
		char *uri = webview_clean_uri(argv[1]);
		WebKitWebView *wv = tabs_current_wv(tw);
		if (wv)
			webview_load_uri(wv, uri);
		g_free(uri);
	}

	gtk_main();

	downloads_shutdown();
	adblock_shutdown();
	bookmarks_shutdown();
	history_shutdown();

	return 0;
}
