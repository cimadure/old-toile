/* shortcuts.c — keybindings for Toile
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <gdk/gdkkeysyms.h>
#include "shortcuts.h"
#include "tabs.h"
#include "webview.h"
#include "bookmarks.h"
#include "window.h"
#include "adblock.h"

/* Ctrl+Left / Ctrl+Right: back / forward */
static gboolean history_key(ToileView *wv, guint keyval)
{
	if (!wv)
		return TRUE;
	if (keyval == GDK_KEY_Left && webview_can_go_back(wv))
		webview_go_back(wv);
	else if (keyval == GDK_KEY_Right && webview_can_go_forward(wv))
		webview_go_forward(wv);
	return TRUE;
}

/* Is the focus in a text entry (URL bar, find bar) or a web view? */
static gboolean focus_takes_arrows(ToileWindow *tw)
{
	GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(tw->window));

	return f && (GTK_IS_EDITABLE(f) ||
	             g_object_get_data(G_OBJECT(f), "toile-tab"));
}

/* A key the web view did not take (no text field of the page has the
 * focus): Ctrl+Left / Ctrl+Right go back and forward, before the
 * scrolled window binds them to horizontal scrolling. */
static gboolean on_view_key(GtkWidget *scroll, GdkEventKey *ev, gpointer data)
{
	(void)scroll;
	if ((ev->state & (GDK_CONTROL_MASK | GDK_SHIFT_MASK | GDK_MOD1_MASK))
	    != GDK_CONTROL_MASK ||
	    (ev->keyval != GDK_KEY_Left && ev->keyval != GDK_KEY_Right))
		return FALSE;
	return history_key(data, ev->keyval);
}

/* Zoom by step, kept within 50% - 300% */
static void zoom_step(ToileView *wv, double step)
{
	double zoom;

	if (!wv)
		return;
	zoom = webview_get_zoom(wv) + step;
	webview_set_zoom(wv, zoom < 0.5 ? 0.5 : zoom > 3.0 ? 3.0 : zoom);
}

/* Ctrl+wheel zooms the page; runs before the engine's own scrolling */
static gboolean on_view_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer data)
{
	static double smooth;
	double dx, dy;

	(void)w;
	if (!(ev->state & GDK_CONTROL_MASK))
		return FALSE;
	switch (ev->direction) {
	case GDK_SCROLL_UP:
		zoom_step(data, 0.1);
		break;
	case GDK_SCROLL_DOWN:
		zoom_step(data, -0.1);
		break;
	case GDK_SCROLL_SMOOTH:
		/* touchpads send small deltas: one step per wheel notch */
		gdk_event_get_scroll_deltas((GdkEvent *)ev, &dx, &dy);
		smooth += dy;
		for (; smooth <= -1.0; smooth += 1.0)
			zoom_step(data, 0.1);
		for (; smooth >= 1.0; smooth -= 1.0)
			zoom_step(data, -0.1);
		break;
	default:
		break;
	}
	return TRUE;
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer data)
{
	(void)widget;
	ToileWindow *tw = data;
	gboolean ctrl  = (ev->state & GDK_CONTROL_MASK) != 0;
	gboolean shift = (ev->state & GDK_SHIFT_MASK)   != 0;
	ToileView *wv = tabs_current_wv(tw);

	/* Escape: close find bar if visible */
	if (ev->keyval == GDK_KEY_Escape) {
		ToileTab *tab = tabs_current(tw);
		if (tab && gtk_widget_get_visible(tab->find_bar)) {
			tabs_close_find(tw);
			return TRUE;
		}
	}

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
				webview_reload(wv);
			return TRUE;

		case GDK_KEY_Left:
		case GDK_KEY_Right:
			/* the URL bar and the page get them first: they
			 * move by word in a text field */
			if (focus_takes_arrows(tw))
				break;
			return history_key(wv, ev->keyval);

		case GDK_KEY_d:
			/* Ctrl+D: bookmark current page (skip in private mode) */
			if (wv && !tw->is_private) {
				const char *uri   = webview_get_uri(wv);
				const char *title = webview_get_title(wv);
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

		case GDK_KEY_f:
			/* Ctrl+F: toggle find bar */
			{
				ToileTab *tab = tabs_current(tw);
				if (tab && gtk_widget_get_visible(tab->find_bar))
					tabs_close_find(tw);
				else
					tabs_show_find(tw);
			}
			return TRUE;

		case GDK_KEY_g:
			/* Ctrl+G: find next; Ctrl+Shift+G: find previous */
			if (wv)
				webview_find(wv, NULL, shift ? -1 : 1);
			return TRUE;

		case GDK_KEY_equal:
		case GDK_KEY_plus:
		case GDK_KEY_KP_Add:
			/* Ctrl+= / Ctrl++: zoom in */
			zoom_step(wv, 0.1);
			return TRUE;

		case GDK_KEY_minus:
		case GDK_KEY_KP_Subtract:
			/* Ctrl+-: zoom out */
			zoom_step(wv, -0.1);
			return TRUE;

		case GDK_KEY_q:
			/* Ctrl+Q: quit */
			window_quit();
			return TRUE;

		case GDK_KEY_0:
		case GDK_KEY_KP_0:
			/* Ctrl+0: reset zoom */
			if (wv)
				webview_set_zoom(wv, 1.0);
			return TRUE;

		case GDK_KEY_S:
			/* Ctrl+Shift+S: screenshot of the visible page */
			if (shift) {
				window_screenshot(tw);
				return TRUE;
			}
			break;

		case GDK_KEY_N:
			/* Ctrl+Shift+N: new private window */
			if (shift) {
				window_new_private(NULL);
				return TRUE;
			}
			break;

		default:
			break;
		}
	}

	/* F5 reload */
	if (ev->keyval == GDK_KEY_F5 && wv) {
		webview_reload(wv);
		return TRUE;
	}

	/* F11 fullscreen toggle */
	if (ev->keyval == GDK_KEY_F11) {
		GdkWindow *gdk_win = gtk_widget_get_window(tw->window);
		GdkWindowState state = gdk_window_get_state(gdk_win);
		if (state & GDK_WINDOW_STATE_FULLSCREEN)
			gtk_window_unfullscreen(GTK_WINDOW(tw->window));
		else
			gtk_window_fullscreen(GTK_WINDOW(tw->window));
		return TRUE;
	}

	return FALSE;
}

void shortcuts_attach_view(GtkWidget *scroll, ToileView *wv)
{
	g_signal_connect(scroll, "key-press-event",
	                 G_CALLBACK(on_view_key), wv);
	g_signal_connect(wv, "scroll-event",
	                 G_CALLBACK(on_view_scroll), wv);
}

void shortcuts_connect(ToileWindow *tw)
{
	g_signal_connect(tw->window, "key-press-event",
	                 G_CALLBACK(on_key_press), tw);
}
