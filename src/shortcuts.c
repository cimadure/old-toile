/* shortcuts.c — keybindings for Toile
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <gdk/gdkkeysyms.h>
#include "shortcuts.h"
#include "tabs.h"
#include "webview.h"
#include "bookmarks.h"
#include "window.h"

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer data)
{
	(void)widget;
	ToileWindow *tw = data;
	gboolean ctrl  = (ev->state & GDK_CONTROL_MASK) != 0;
	gboolean shift = (ev->state & GDK_SHIFT_MASK)   != 0;
	WebKitWebView *wv = tabs_current_wv(tw);

	if (ctrl) {
		switch (ev->keyval) {
		case GDK_KEY_t:
			tabs_new_tab(tw, NULL);
			return TRUE;

		case GDK_KEY_w:
			tabs_close_current(tw);
			return TRUE;

		case GDK_KEY_l:
			gtk_widget_grab_focus(tw->urlbar);
			gtk_editable_select_region(GTK_EDITABLE(tw->urlbar), 0, -1);
			return TRUE;

		case GDK_KEY_Tab:
			if (shift) {
				gtk_notebook_prev_page(GTK_NOTEBOOK(tw->notebook));
			} else {
				gtk_notebook_next_page(GTK_NOTEBOOK(tw->notebook));
			}
			return TRUE;

		case GDK_KEY_ISO_Left_Tab:
			gtk_notebook_prev_page(GTK_NOTEBOOK(tw->notebook));
			return TRUE;

		case GDK_KEY_r:
			if (wv)
				webkit_web_view_reload(wv);
			return TRUE;

		case GDK_KEY_Left:
			if (wv && webkit_web_view_can_go_back(wv))
				webkit_web_view_go_back(wv);
			return TRUE;

		case GDK_KEY_Right:
			if (wv && webkit_web_view_can_go_forward(wv))
				webkit_web_view_go_forward(wv);
			return TRUE;

		case GDK_KEY_d:
			/* Ctrl+D: bookmark current page */
			if (wv) {
				const char *uri   = webkit_web_view_get_uri(wv);
				const char *title = webkit_web_view_get_title(wv);
				if (uri)
					bookmarks_add(uri, title);
			}
			return TRUE;

		case GDK_KEY_b:
			/* Ctrl+B: show bookmarks */
			window_bookmarks_show(tw);
			return TRUE;

		case GDK_KEY_h:
			/* Ctrl+H: show history */
			window_history_show(tw);
			return TRUE;

		case GDK_KEY_j:
			/* Ctrl+J: toggle downloads panel */
			if (gtk_widget_get_visible(tw->downloads_bar))
				gtk_widget_hide(tw->downloads_bar);
			else
				gtk_widget_show(tw->downloads_bar);
			return TRUE;

		default:
			break;
		}
	}

	/* F5 reload */
	if (ev->keyval == GDK_KEY_F5 && wv) {
		webkit_web_view_reload(wv);
		return TRUE;
	}

	return FALSE;
}

void shortcuts_connect(ToileWindow *tw)
{
	g_signal_connect(tw->window, "key-press-event",
	                 G_CALLBACK(on_key_press), tw);
}
