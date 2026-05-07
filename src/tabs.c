/* tabs.c — GtkNotebook tab management
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include "tabs.h"
#include "window.h"
#include "webview.h"

static void on_title_changed(WebKitWebView *wv, GParamSpec *ps, gpointer data);
static void on_uri_changed(WebKitWebView *wv, GParamSpec *ps, gpointer data);
static WebKitWebView *on_create(WebKitWebView *wv,
                                WebKitNavigationAction *action, gpointer data);
static gboolean on_context_menu(WebKitWebView *wv, WebKitContextMenu *menu,
                                GdkEvent *event, WebKitHitTestResult *hit,
                                gpointer data);

static GtkWidget *make_tab_label(ToileWindow *tw, ToileTab *tab)
{
	GtkWidget *box   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	GtkWidget *label = gtk_label_new("New Tab");
	GtkWidget *btn   = gtk_button_new();
	GtkWidget *icon  = gtk_image_new_from_icon_name("window-close-symbolic",
	                                                 GTK_ICON_SIZE_MENU);

	gtk_button_set_image(GTK_BUTTON(btn), icon);
	gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
	g_object_set(btn, "margin", 0, NULL);

	gtk_box_pack_start(GTK_BOX(box), label, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(box), btn,   FALSE, FALSE, 0);
	gtk_widget_show_all(box);

	g_object_set_data(G_OBJECT(tab->container), "tab-label", label);
	g_signal_connect_swapped(btn, "clicked",
	                         G_CALLBACK(tabs_close_current), tw);
	return box;
}

static void on_tab_switch(GtkNotebook *nb, GtkWidget *page,
                          guint page_num, gpointer data)
{
	(void)nb; (void)page; (void)page_num;
	window_sync_tab(data);
}

/* Core: attach an existing scroll+wv pair as a new tab (does not load URL). */
ToileTab *tabs_attach_webview(ToileWindow *tw, GtkWidget *scroll,
                              WebKitWebView *wv)
{
	ToileTab *tab  = g_new0(ToileTab, 1);
	tab->container = scroll;
	tab->wv        = wv;

	GtkWidget *label_box = make_tab_label(tw, tab);
	g_object_set_data_full(G_OBJECT(tab->container), "toile-tab",
	                        tab, g_free);

	g_signal_connect(wv, "notify::title",   G_CALLBACK(on_title_changed), tw);
	g_signal_connect(wv, "notify::uri",     G_CALLBACK(on_uri_changed),   tw);
	g_signal_connect(wv, "create",          G_CALLBACK(on_create),        tw);
	g_signal_connect(wv, "context-menu",    G_CALLBACK(on_context_menu),  tw);

	gtk_notebook_append_page(GTK_NOTEBOOK(tw->notebook),
	                         tab->container, label_box);
	gtk_notebook_set_tab_reorderable(GTK_NOTEBOOK(tw->notebook),
	                                 tab->container, TRUE);
	gtk_widget_show_all(tab->container);

	int idx = gtk_notebook_page_num(GTK_NOTEBOOK(tw->notebook),
	                                tab->container);
	gtk_notebook_set_current_page(GTK_NOTEBOOK(tw->notebook), idx);

	g_signal_handlers_disconnect_by_func(tw->notebook, on_tab_switch, tw);
	g_signal_connect(tw->notebook, "switch-page",
	                 G_CALLBACK(on_tab_switch), tw);

	return tab;
}

ToileTab *tabs_new_tab(ToileWindow *tw, const char *uri)
{
	WebKitWebView *wv;
	GtkWidget *scroll = webview_new(&wv);
	ToileTab  *tab    = tabs_attach_webview(tw, scroll, wv);
	webview_load_uri(wv, uri ? uri : tw->prefs.home_url);
	return tab;
}

void tabs_close_current(ToileWindow *tw)
{
	int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(tw->notebook));
	if (n <= 1) {
		gtk_widget_destroy(tw->window);
		return;
	}
	int cur = gtk_notebook_get_current_page(GTK_NOTEBOOK(tw->notebook));
	gtk_notebook_remove_page(GTK_NOTEBOOK(tw->notebook), cur);
}

ToileTab *tabs_current(ToileWindow *tw)
{
	int cur = gtk_notebook_get_current_page(GTK_NOTEBOOK(tw->notebook));
	if (cur < 0)
		return NULL;
	GtkWidget *page = gtk_notebook_get_nth_page(
		GTK_NOTEBOOK(tw->notebook), cur);
	return g_object_get_data(G_OBJECT(page), "toile-tab");
}

WebKitWebView *tabs_current_wv(ToileWindow *tw)
{
	ToileTab *t = tabs_current(tw);
	return t ? t->wv : NULL;
}

/* --- WebKit signal handlers --------------------------------------------- */

static void on_title_changed(WebKitWebView *wv, GParamSpec *ps, gpointer data)
{
	(void)ps;
	ToileWindow *tw = data;

	const char *title = webkit_web_view_get_title(wv);
	if (!title || *title == '\0')
		title = WIN_TITLE;

	/* Update tab label for this webview regardless of whether it's current */
	int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(tw->notebook));
	for (int i = 0; i < n; i++) {
		GtkWidget *page = gtk_notebook_get_nth_page(
			GTK_NOTEBOOK(tw->notebook), i);
		ToileTab *t = g_object_get_data(G_OBJECT(page), "toile-tab");
		if (t && t->wv == wv) {
			GtkWidget *lbl = g_object_get_data(G_OBJECT(page), "tab-label");
			if (lbl)
				gtk_label_set_text(GTK_LABEL(lbl), title);
			break;
		}
	}

	if (wv != tabs_current_wv(tw))
		return;

	char *wtitle = g_strdup_printf("%s — %s", title, WIN_TITLE);
	gtk_window_set_title(GTK_WINDOW(tw->window), wtitle);
	g_free(wtitle);
}

static void on_uri_changed(WebKitWebView *wv, GParamSpec *ps, gpointer data)
{
	(void)ps;
	ToileWindow *tw = data;
	if (wv != tabs_current_wv(tw))
		return;
	const char *uri = webkit_web_view_get_uri(wv);
	if (uri)
		gtk_entry_set_text(GTK_ENTRY(tw->urlbar), uri);
}

/* Called when WebKit wants to open a new window (target=_blank, etc.).
 * Must use webkit_web_view_new_with_related_view() so the new view shares
 * the same WebContext/cookie store — otherwise WebKit asserts on WindowFeatures. */
static WebKitWebView *on_create(WebKitWebView *wv,
                                WebKitNavigationAction *action, gpointer data)
{
	(void)action;
	ToileWindow *tw = data;
	WebKitWebView *new_wv;
	GtkWidget *scroll = webview_new_related(wv, &new_wv);
	tabs_attach_webview(tw, scroll, new_wv);
	return new_wv;
}

static void menu_open_in_new_tab(GtkMenuItem *item, gpointer data)
{
	(void)item;
	ToileWindow *tw = data;
	if (tw->context_link_uri) {
		tabs_new_tab(tw, tw->context_link_uri);
		g_free(tw->context_link_uri);
		tw->context_link_uri = NULL;
	}
}

static void menu_copy_link_uri(GtkMenuItem *item, gpointer data)
{
	(void)item;
	ToileWindow *tw = data;
	if (tw->context_link_uri) {
		GtkClipboard *clip = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
		gtk_clipboard_set_text(clip, tw->context_link_uri, -1);
	}
}

/* For links: suppress WebKit's menu and show a plain GtkMenu.
 * For non-links: return FALSE to let WebKit show its default menu.
 *
 * Note: the GdkEvent *event signal parameter is NULL in webkit2gtk >= 2.40;
 * use webkit_context_menu_get_event(menu) instead. */
static gboolean on_context_menu(WebKitWebView *wv, WebKitContextMenu *menu,
                                GdkEvent *event, WebKitHitTestResult *hit,
                                gpointer data)
{
	(void)wv; (void)event;
	ToileWindow *tw = data;

	if (!hit || !webkit_hit_test_result_context_is_link(hit))
		return FALSE;

	const char *link_uri = webkit_hit_test_result_get_link_uri(hit);
	if (!link_uri)
		return FALSE;

	g_free(tw->context_link_uri);
	tw->context_link_uri = g_strdup(link_uri);

	GtkWidget *popup    = gtk_menu_new();
	GtkWidget *open_tab = gtk_menu_item_new_with_label("Open Link in New Tab");
	GtkWidget *copy_uri = gtk_menu_item_new_with_label("Copy Link URL");

	g_signal_connect(open_tab, "activate", G_CALLBACK(menu_open_in_new_tab), tw);
	g_signal_connect(copy_uri, "activate", G_CALLBACK(menu_copy_link_uri),   tw);

	gtk_menu_shell_append(GTK_MENU_SHELL(popup), open_tab);
	gtk_menu_shell_append(GTK_MENU_SHELL(popup), copy_uri);
	gtk_widget_show_all(popup);

	/* webkit_context_menu_get_event() is the safe way to get the trigger
	 * event in webkit2gtk 2.40+ where the signal parameter is NULL. */
	gtk_menu_popup_at_pointer(GTK_MENU(popup),
	                          webkit_context_menu_get_event(menu));
	return TRUE;
}
