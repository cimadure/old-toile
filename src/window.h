/* window.h — main window struct and interface
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef WINDOW_H
#define WINDOW_H

#include <gtk/gtk.h>
#include "webview.h"
#include "prefs.h"
#include "config.h"

	/* Central state for one browser window. */
typedef struct _ToileWindow {
	GtkWidget          *window;
	GtkWidget          *notebook;
	GtkWidget          *urlbar;
	GtkWidget          *toolbar;
	GtkWidget          *btn_back;
	GtkWidget          *btn_fwd;
	GtkWidget          *btn_reload;
	GtkWidget          *btn_private;
	GtkWidget          *btn_bmarks;
	GtkWidget          *btn_menu;
	GtkWidget          *popover_bmarks;
	GtkWidget          *downloads_bar;
	GtkWidget          *vbox;
	GtkEntryCompletion *url_completion;
	gboolean            is_private;
	ToileContext       *private_ctx;  /* non-NULL only for private windows */
	ToilePrefs          prefs;
} ToileWindow;

/* Build and show the main window, its first tab on uri (NULL: the home
 * page); returns the ToileWindow (heap-allocated). */
ToileWindow *window_new(const char *uri);

/* Build a private/ephemeral window — no persistent cookies, history, cache. */
ToileWindow *window_new_private(const char *uri);

/* Sync URL bar, title, and button sensitivity to the current tab. */
void window_sync_tab(ToileWindow *tw);

/* Show bookmarks popover anchored to the ★ button. */
void window_bookmarks_show(ToileWindow *tw);

/* Show history popover. */
void window_history_show(ToileWindow *tw);

/* Build the downloads bar widget (called from window_new). */
GtkWidget *build_downloads_bar(void);

/* Save the visible part of the current tab to a PNG in the pictures
 * directory (else downloads, else home), shown in a popover. */
void window_screenshot(ToileWindow *tw);

/* A button showing the theme's symbolic icon, or glyph when the icon
 * theme lacks it. */
GtkWidget *window_icon_button(const char *icon, const char *glyph);

/* Close every window and leave the main loop (Ctrl+Q, menu Quit). */
void window_quit(void);

#endif /* WINDOW_H */
