/* tabs.c — GtkNotebook tab management
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include <gio/gio.h>
#include <pango/pango.h>
#include "tabs.h"
#include "window.h"
#include "webview.h"
#include "history.h"
#include "bookmarks.h"

static void on_title_changed(WebKitWebView *wv, GParamSpec *ps, gpointer data);
static void on_load_changed(WebKitWebView *wv, WebKitLoadEvent event, gpointer data);
static WebKitWebView *on_create(WebKitWebView *wv,
                                WebKitNavigationAction *action, gpointer data);
static gboolean on_context_menu(WebKitWebView *wv, WebKitContextMenu *menu,
                                GdkEvent *event, WebKitHitTestResult *hit,
                                gpointer data);

static void tab_add_class(GtkWidget *w, const char *cls)
{
	gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
}

static GtkWidget *make_tab_label(ToileWindow *tw, ToileTab *tab)
{
	GtkWidget *box   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget *label = gtk_label_new("New Tab");
	GtkWidget *btn   = gtk_button_new_with_label("×");

	tab_add_class(label, "toile-tab-label");
	tab_add_class(btn,   "toile-tab-close");

	gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_label_set_width_chars(GTK_LABEL(label), 10);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 22);

	gtk_box_pack_start(GTK_BOX(box), label, TRUE,  TRUE,  0);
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

/* ── Find bar ──────────────────────────────────────────────────── */

typedef struct {
	ToileTab   *tab;
	GtkWidget  *count_label;
} FindData;

static void on_find_changed(GtkEditable *editable, gpointer data)
{
	FindData *fd = data;
	const char *text = gtk_entry_get_text(GTK_ENTRY(editable));
	WebKitFindController *ctrl =
		webkit_web_view_get_find_controller(fd->tab->wv);
	if (text && *text) {
		webkit_find_controller_search(ctrl, text,
		    WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE |
		    WEBKIT_FIND_OPTIONS_WRAP_AROUND, 100);
	} else {
		webkit_find_controller_search_finish(ctrl);
		gtk_label_set_text(GTK_LABEL(fd->count_label), "");
	}
}

static void on_find_prev(GtkButton *btn, gpointer data)
{
	(void)btn;
	FindData *fd = data;
	WebKitFindController *ctrl =
		webkit_web_view_get_find_controller(fd->tab->wv);
	webkit_find_controller_search_previous(ctrl);
}

static void on_find_next(GtkButton *btn, gpointer data)
{
	(void)btn;
	FindData *fd = data;
	WebKitFindController *ctrl =
		webkit_web_view_get_find_controller(fd->tab->wv);
	webkit_find_controller_search_next(ctrl);
}

static void on_find_close(GtkButton *btn, gpointer data)
{
	(void)btn;
	FindData *fd = data;
	WebKitFindController *ctrl =
		webkit_web_view_get_find_controller(fd->tab->wv);
	webkit_find_controller_search_finish(ctrl);
	gtk_widget_hide(fd->tab->find_bar);
}

static void on_found_text(WebKitFindController *ctrl, guint match_count,
                          gpointer data)
{
	(void)ctrl;
	GtkWidget *lbl = data;
	char *s = g_strdup_printf("%u matches", match_count);
	gtk_label_set_text(GTK_LABEL(lbl), s);
	g_free(s);
}

static void on_failed_to_find(WebKitFindController *ctrl, gpointer data)
{
	(void)ctrl;
	GtkWidget *lbl = data;
	gtk_label_set_text(GTK_LABEL(lbl), "No matches");
}

static GtkWidget *build_find_bar(ToileTab *tab)
{
	GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	tab_add_class(bar, "toile-find-bar");

	tab->find_entry       = gtk_entry_new();
	GtkWidget *btn_prev   = gtk_button_new_with_label("↑");
	GtkWidget *btn_next   = gtk_button_new_with_label("↓");
	GtkWidget *count_lbl  = gtk_label_new("");
	GtkWidget *btn_close  = gtk_button_new_with_label("×");

	gtk_entry_set_placeholder_text(GTK_ENTRY(tab->find_entry), "Find…");
	tab_add_class(btn_prev,  "toile-btn");
	tab_add_class(btn_next,  "toile-btn");
	tab_add_class(btn_close, "toile-btn");
	gtk_button_set_relief(GTK_BUTTON(btn_prev),  GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(btn_next),  GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(btn_close), GTK_RELIEF_NONE);

	gtk_box_pack_start(GTK_BOX(bar), tab->find_entry, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), btn_prev,        FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), btn_next,        FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), count_lbl,       TRUE,  TRUE,  0);
	gtk_box_pack_end  (GTK_BOX(bar), btn_close,       FALSE, FALSE, 0);

	FindData *fd = g_new0(FindData, 1);
	fd->tab         = tab;
	fd->count_label = count_lbl;
	g_object_set_data_full(G_OBJECT(bar), "find-data", fd, g_free);

	g_signal_connect(tab->find_entry, "changed",
	                 G_CALLBACK(on_find_changed), fd);
	g_signal_connect(btn_prev,  "clicked", G_CALLBACK(on_find_prev), fd);
	g_signal_connect(btn_next,  "clicked", G_CALLBACK(on_find_next), fd);
	g_signal_connect(btn_close, "clicked", G_CALLBACK(on_find_close), fd);

	WebKitFindController *ctrl =
		webkit_web_view_get_find_controller(tab->wv);
	g_signal_connect(ctrl, "found-text",
	                 G_CALLBACK(on_found_text), count_lbl);
	g_signal_connect(ctrl, "failed-to-find-text",
	                 G_CALLBACK(on_failed_to_find), count_lbl);

	return bar;
}

/* ── Core tab management ───────────────────────────────────────── */

/* Core: attach an existing scroll+wv pair as a new tab (does not load URL). */
ToileTab *tabs_attach_webview(ToileWindow *tw, GtkWidget *scroll,
                              WebKitWebView *wv)
{
	ToileTab *tab  = g_new0(ToileTab, 1);
	tab->scroll    = scroll;
	tab->wv        = wv;

	/* Wrap scroll + find_bar in an outer GtkBox */
	GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	tab->find_bar    = build_find_bar(tab);
	gtk_widget_set_no_show_all(tab->find_bar, TRUE);

	gtk_box_pack_start(GTK_BOX(outer), scroll,        TRUE,  TRUE,  0);
	gtk_box_pack_start(GTK_BOX(outer), tab->find_bar, FALSE, FALSE, 0);

	tab->container = outer;

	GtkWidget *label_box = make_tab_label(tw, tab);
	g_object_set_data_full(G_OBJECT(tab->container), "toile-tab",
	                        tab, g_free);

	g_signal_connect(wv, "notify::title",  G_CALLBACK(on_title_changed), tw);
	g_signal_connect(wv, "load-changed",   G_CALLBACK(on_load_changed),  tw);
	g_signal_connect(wv, "create",         G_CALLBACK(on_create),        tw);
	g_signal_connect(wv, "context-menu",   G_CALLBACK(on_context_menu),  tw);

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

void tabs_show_find(ToileWindow *tw)
{
	ToileTab *tab = tabs_current(tw);
	if (!tab)
		return;
	gtk_widget_show(tab->find_bar);
	gtk_widget_grab_focus(tab->find_entry);
}

void tabs_close_find(ToileWindow *tw)
{
	ToileTab *tab = tabs_current(tw);
	if (!tab)
		return;
	WebKitFindController *ctrl =
		webkit_web_view_get_find_controller(tab->wv);
	webkit_find_controller_search_finish(ctrl);
	gtk_widget_hide(tab->find_bar);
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

/* load-changed fires at every navigation step (started, redirected,
 * committed, finished) — more reliable than notify::uri in webkit2gtk 2.50. */
static void on_load_changed(WebKitWebView *wv, WebKitLoadEvent event,
                            gpointer data)
{
	ToileWindow *tw = data;
	if (wv != tabs_current_wv(tw))
		return;

	const char *uri = webkit_web_view_get_uri(wv);
	if (uri)
		gtk_entry_set_text(GTK_ENTRY(tw->urlbar), uri);

	/* Refresh back/forward sensitivity once navigation completes */
	if (event == WEBKIT_LOAD_FINISHED) {
		gtk_widget_set_sensitive(tw->btn_back,
		                         webkit_web_view_can_go_back(wv));
		gtk_widget_set_sensitive(tw->btn_fwd,
		                         webkit_web_view_can_go_forward(wv));
		/* Record in history */
		const char *title = webkit_web_view_get_title(wv);
		history_add(uri, title);
	}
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

/* GAction activate callback — bookmarks the current page. */
static void on_bmark_activate(GSimpleAction *act, GVariant *param, gpointer data)
{
	(void)act; (void)param;
	ToileWindow *tw = data;
	WebKitWebView *wv = tabs_current_wv(tw);
	if (!wv) return;
	const char *uri   = webkit_web_view_get_uri(wv);
	const char *title = webkit_web_view_get_title(wv);
	if (uri)
		bookmarks_add(uri, title);
}

/* Add "Bookmark This Page" to WebKit's default context menu.
 * We append to the existing menu and return FALSE so WebKit still shows it.
 * No custom GtkMenu popup — that was the source of the earlier crash. */
static gboolean on_context_menu(WebKitWebView *wv, WebKitContextMenu *menu,
                                GdkEvent *event, WebKitHitTestResult *hit,
                                gpointer data)
{
	(void)wv; (void)event; (void)hit;
	ToileWindow *tw = data;

	if (!menu) return FALSE;

	GSimpleAction *act = g_simple_action_new("bookmark-page", NULL);
	g_simple_action_set_enabled(act, TRUE);
	g_signal_connect(act, "activate", G_CALLBACK(on_bmark_activate), tw);

	webkit_context_menu_append(menu, webkit_context_menu_item_new_separator());
	webkit_context_menu_append(menu,
		webkit_context_menu_item_new_from_gaction(
			G_ACTION(act), "Bookmark This Page", NULL));

	g_object_unref(act);
	return FALSE; /* let WebKit display the menu */
}
