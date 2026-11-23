/* toile.c — main(), GTK/WebKit init
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <stdio.h>
#include <string.h>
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

static void usage(void)
{
	printf("Toile %s - lightweight web browser for SliTaz GNU/Linux\n"
	       "\n"
	       "Usage: toile [option] [URL]\n"
	       "\n"
	       "Commands:\n"
	       "  toile              open a window on the home page\n"
	       "  toile URL          open URL in the first tab\n"
	       "\n"
	       "Options:\n"
	       "  -h, --help         show this help and exit\n"
	       "  -V, --version      show the version and exit\n"
	       "\n"
	       "Examples:\n"
	       "  toile slitaz.org\n"
	       "  toile toile://about\n"
	       "\n"
	       "About:\n"
	       "  Keyboard shortcuts: toile://home\n"
	       "  Source: https://hg.slitaz.org/toile\n",
	       VERSION);
}

int main(int argc, char *argv[])
{
	/* Options first, before GTK: they must work without a display */
	if (argc >= 2 && argv[1][0] == '-') {
		if (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")) {
			usage();
			return 0;
		}
		if (!strcmp(argv[1], "-V") || !strcmp(argv[1], "--version")) {
			printf("toile %s\n", VERSION);
			return 0;
		}
		fprintf(stderr, "toile: unknown option: %s\n"
			"Try 'toile --help' for more information.\n", argv[1]);
		return 1;
	}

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
