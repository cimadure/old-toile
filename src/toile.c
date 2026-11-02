/* toile.c — main(), GTK/WebKit init
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <gtk/gtk.h>
#include "window.h"
#include "tabs.h"
#include "webview.h"
#include "bookmarks.h"
#include "history.h"
#ifndef ENGINE_SOIE
#include "adblock.h"
#endif
#include "downloads.h"

int main(int argc, char *argv[])
{
	gtk_init(&argc, &argv);

	bookmarks_init();
	history_init();
#ifndef ENGINE_SOIE
	adblock_init();
#endif
	webview_init();

	/* Window icon: data/toile.svg next to ./toile, else the hicolor theme one */
	char *icon = webview_find_data_file("toile.svg");
	if (!g_file_test(icon, G_FILE_TEST_EXISTS) ||
	    !gtk_window_set_default_icon_from_file(icon, NULL))
		gtk_window_set_default_icon_name("toile");
	g_free(icon);

	/* Optional: URL from the command line, in the first tab */
	char *uri = argc >= 2 ? webview_clean_uri(argv[1]) : NULL;
	window_new(uri);
	g_free(uri);

	gtk_main();

	downloads_shutdown();
#ifndef ENGINE_SOIE
	adblock_shutdown();
#endif
	bookmarks_shutdown();
	history_shutdown();

	return 0;
}
