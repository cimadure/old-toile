/* window.c — main window, layout, toolbar, urlbar
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include "window.h"
#include "tabs.h"
#include "webview.h"
#include "shortcuts.h"
#include "prefs.h"

#ifndef PREFIX
#define PREFIX "/usr/local"
#endif

/* Load data/style.css (dev) or $(PREFIX)/share/toile/style.css (installed). */
static void load_css(void)
{
	GtkCssProvider *css = gtk_css_provider_new();
	GError *err = NULL;

	if (!gtk_css_provider_load_from_path(css, "data/style.css", &err)) {
		g_clear_error(&err);
		char *path = g_build_filename(PREFIX, "share", "toile",
		                              "style.css", NULL);
		if (!gtk_css_provider_load_from_path(css, path, &err)) {
			g_warning("toile: style.css not found: %s", err->message);
			g_clear_error(&err);
		}
		g_free(path);
	}

	gtk_style_context_add_provider_for_screen(
		gdk_screen_get_default(),
		GTK_STYLE_PROVIDER(css),
		GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(css);
}

static void add_class(GtkWidget *w, const char *cls)
{
	gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
}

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

static void on_btn_new_tab(GtkButton *btn, gpointer data)
{
	(void)btn;
	tabs_new_tab(data, NULL);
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
	GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	add_class(bar, "toile-toolbar");

	/* Equal spacers on both sides center the nav group */
	GtkWidget *spacer_l = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget *spacer_r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

	/* Nav group: [← → ↻] + [URL bar — width controlled by CSS] */
	GtkWidget *nav = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	add_class(nav, "toile-nav");

	tw->btn_back   = gtk_button_new_with_label("←");
	tw->btn_fwd    = gtk_button_new_with_label("→");
	tw->btn_reload = gtk_button_new_with_label("↻");
	tw->urlbar     = gtk_entry_new();

	add_class(tw->btn_back,   "toile-btn");
	add_class(tw->btn_fwd,    "toile-btn");
	add_class(tw->btn_reload, "toile-btn");
	add_class(tw->urlbar,     "toile-urlbar");

	gtk_button_set_relief(GTK_BUTTON(tw->btn_back),   GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(tw->btn_fwd),    GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(tw->btn_reload), GTK_RELIEF_NONE);

	gtk_widget_set_tooltip_text(tw->btn_back,   "Back (Ctrl+Left)");
	gtk_widget_set_tooltip_text(tw->btn_fwd,    "Forward (Ctrl+Right)");
	gtk_widget_set_tooltip_text(tw->btn_reload, "Reload (F5)");
	gtk_widget_set_tooltip_text(tw->urlbar,     "Address bar (Ctrl+L)");
	gtk_entry_set_placeholder_text(GTK_ENTRY(tw->urlbar), "Enter URL…");

	g_signal_connect(tw->btn_back,   "clicked", G_CALLBACK(on_btn_back),        tw);
	g_signal_connect(tw->btn_fwd,    "clicked", G_CALLBACK(on_btn_fwd),         tw);
	g_signal_connect(tw->btn_reload, "clicked", G_CALLBACK(on_btn_reload),      tw);
	g_signal_connect(tw->urlbar,     "activate",G_CALLBACK(on_urlbar_activate), tw);

	gtk_box_pack_start(GTK_BOX(nav), tw->btn_back,   FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(nav), tw->btn_fwd,    FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(nav), tw->btn_reload, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(nav), tw->urlbar,     TRUE,  TRUE,  0);

	/* [spacer][nav][spacer] — equal spacers center the nav group */
	gtk_box_pack_start(GTK_BOX(bar), spacer_l, TRUE,  TRUE,  0);
	gtk_box_pack_start(GTK_BOX(bar), nav,      FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), spacer_r, TRUE,  TRUE,  0);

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

	load_css();

	tw->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	add_class(tw->window, "toile-window");
	gtk_window_set_title(GTK_WINDOW(tw->window), WIN_TITLE);
	gtk_window_set_default_size(GTK_WINDOW(tw->window),
	                            tw->prefs.win_width, tw->prefs.win_height);
	g_signal_connect(tw->window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

	GtkWidget *vbox    = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *toolbar = build_toolbar(tw);
	tw->toolbar        = toolbar;

	tw->notebook = gtk_notebook_new();
	gtk_notebook_set_scrollable(GTK_NOTEBOOK(tw->notebook), TRUE);

	/* + button pinned to the right of the tab bar */
	GtkWidget *btn_new = gtk_button_new_with_label("+");
	add_class(btn_new, "toile-newtab");
	gtk_button_set_relief(GTK_BUTTON(btn_new), GTK_RELIEF_NONE);
	gtk_widget_set_tooltip_text(btn_new, "New tab (Ctrl+T)");
	g_signal_connect(btn_new, "clicked", G_CALLBACK(on_btn_new_tab), tw);
	gtk_notebook_set_action_widget(GTK_NOTEBOOK(tw->notebook),
	                               btn_new, GTK_PACK_END);
	gtk_widget_show(btn_new);

	gtk_box_pack_start(GTK_BOX(vbox), toolbar,      FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(vbox), tw->notebook, TRUE,  TRUE,  0);

	gtk_container_add(GTK_CONTAINER(tw->window), vbox);

	shortcuts_connect(tw);

	gtk_widget_show_all(tw->window);

	tabs_new_tab(tw, NULL);

	return tw;
}
