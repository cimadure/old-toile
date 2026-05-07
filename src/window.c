/* window.c — main window, layout, toolbar, urlbar
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include "window.h"
#include "tabs.h"
#include "webview.h"
#include "shortcuts.h"
#include "prefs.h"

static void on_urlbar_activate(GtkEntry *entry, gpointer data)
{
	ToileWindow *tw = data;
	const char *text = gtk_entry_get_text(entry);
	char *uri = webview_clean_uri(text);
	WebKitWebView *wv = tabs_current_wv(tw);
	if (wv)
		webview_load_uri(wv, uri);
	g_free(uri);
}

static void on_btn_back(GtkButton *btn, gpointer data)
{
	(void)btn;
	ToileWindow *tw = data;
	WebKitWebView *wv = tabs_current_wv(tw);
	if (wv && webkit_web_view_can_go_back(wv))
		webkit_web_view_go_back(wv);
}

static void on_btn_fwd(GtkButton *btn, gpointer data)
{
	(void)btn;
	ToileWindow *tw = data;
	WebKitWebView *wv = tabs_current_wv(tw);
	if (wv && webkit_web_view_can_go_forward(wv))
		webkit_web_view_go_forward(wv);
}

static void on_btn_reload(GtkButton *btn, gpointer data)
{
	(void)btn;
	ToileWindow *tw = data;
	WebKitWebView *wv = tabs_current_wv(tw);
	if (wv)
		webkit_web_view_reload(wv);
}

static GtkWidget *build_toolbar(ToileWindow *tw)
{
	GtkWidget *bar  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);

	tw->btn_back   = gtk_button_new_from_icon_name("go-previous-symbolic",
	                                                GTK_ICON_SIZE_BUTTON);
	tw->btn_fwd    = gtk_button_new_from_icon_name("go-next-symbolic",
	                                                GTK_ICON_SIZE_BUTTON);
	tw->btn_reload = gtk_button_new_from_icon_name("view-refresh-symbolic",
	                                                GTK_ICON_SIZE_BUTTON);
	tw->urlbar     = gtk_entry_new();

	gtk_widget_set_tooltip_text(tw->btn_back,   "Back (Ctrl+Left)");
	gtk_widget_set_tooltip_text(tw->btn_fwd,    "Forward (Ctrl+Right)");
	gtk_widget_set_tooltip_text(tw->btn_reload, "Reload (F5)");
	gtk_widget_set_tooltip_text(tw->urlbar,     "Address bar (Ctrl+L)");

	gtk_entry_set_placeholder_text(GTK_ENTRY(tw->urlbar), "Enter URL…");

	g_signal_connect(tw->btn_back,   "clicked", G_CALLBACK(on_btn_back),   tw);
	g_signal_connect(tw->btn_fwd,    "clicked", G_CALLBACK(on_btn_fwd),    tw);
	g_signal_connect(tw->btn_reload, "clicked", G_CALLBACK(on_btn_reload), tw);
	g_signal_connect(tw->urlbar, "activate",    G_CALLBACK(on_urlbar_activate), tw);

	gtk_box_pack_start(GTK_BOX(bar), tw->btn_back,   FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), tw->btn_fwd,    FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), tw->btn_reload, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), tw->urlbar,     TRUE,  TRUE,  4);

	gtk_widget_set_margin_start(bar, 2);
	gtk_widget_set_margin_end(bar, 2);
	gtk_widget_set_margin_top(bar, 2);
	gtk_widget_set_margin_bottom(bar, 2);

	return bar;
}

void window_sync_tab(ToileWindow *tw)
{
	WebKitWebView *wv = tabs_current_wv(tw);
	if (!wv)
		return;

	const char *uri = webkit_web_view_get_uri(wv);
	if (uri)
		gtk_entry_set_text(GTK_ENTRY(tw->urlbar), uri);

	gtk_widget_set_sensitive(tw->btn_back,
	                         webkit_web_view_can_go_back(wv));
	gtk_widget_set_sensitive(tw->btn_fwd,
	                         webkit_web_view_can_go_forward(wv));

	const char *title = webkit_web_view_get_title(wv);
	if (!title || *title == '\0')
		title = WIN_TITLE;
	char *wtitle = g_strdup_printf("%s — %s", title, WIN_TITLE);
	gtk_window_set_title(GTK_WINDOW(tw->window), wtitle);
	g_free(wtitle);
}

ToileWindow *window_new(void)
{
	ToileWindow *tw = g_new0(ToileWindow, 1);
	prefs_load(&tw->prefs);

	tw->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(tw->window), WIN_TITLE);
	gtk_window_set_default_size(GTK_WINDOW(tw->window),
	                            tw->prefs.win_width, tw->prefs.win_height);
	g_signal_connect(tw->window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

	GtkWidget *vbox    = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *toolbar = build_toolbar(tw);
	tw->toolbar        = toolbar;

	tw->notebook = gtk_notebook_new();
	gtk_notebook_set_scrollable(GTK_NOTEBOOK(tw->notebook), TRUE);

	gtk_box_pack_start(GTK_BOX(vbox), toolbar,      FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(vbox), tw->notebook, TRUE,  TRUE,  0);

	gtk_container_add(GTK_CONTAINER(tw->window), vbox);

	shortcuts_connect(tw);

	gtk_widget_show_all(tw->window);

	tabs_new_tab(tw, NULL);

	return tw;
}
