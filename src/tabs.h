/* tabs.h — GtkNotebook tab management
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef TABS_H
#define TABS_H

#include <gtk/gtk.h>
#include <webkit2/webkit2.h>

typedef struct _ToileWindow ToileWindow;

/* One browser tab: outer container (GtkBox), scroll, webview, find bar. */
typedef struct {
	ToileWindow   *tw;          /* owning window (back-pointer) */
	GtkWidget     *container;   /* GtkBox: scroll + find_bar */
	GtkWidget     *scroll;      /* GtkScrolledWindow */
	WebKitWebView *wv;
	GtkWidget     *find_bar;
	GtkWidget     *find_entry;
} ToileTab;

/* Attaches an already-created webview+scroll into a new tab (no load).
 * Used by the WebKit create signal to adopt _blank targets. */
ToileTab *tabs_attach_webview(ToileWindow *tw, GtkWidget *scroll,
                              WebKitWebView *wv);

/* Opens a new tab loading uri (or home URL if NULL). Returns the tab. */
ToileTab *tabs_new_tab(ToileWindow *tw, const char *uri);

/* Closes the current tab; if it was the last tab, destroys the window. */
void tabs_close_current(ToileWindow *tw);

/* Closes a specific tab; if it was the last tab, destroys the window. */
void tabs_close_tab(ToileWindow *tw, ToileTab *tab);

/* Returns the ToileTab for the currently visible notebook page. */
ToileTab *tabs_current(ToileWindow *tw);

/* Returns the WebKitWebView of the current tab (convenience). */
WebKitWebView *tabs_current_wv(ToileWindow *tw);

/* Show the find bar for the current tab and focus the entry. */
void tabs_show_find(ToileWindow *tw);

/* Hide the find bar and finish the search. */
void tabs_close_find(ToileWindow *tw);

#endif /* TABS_H */
