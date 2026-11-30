/* tabs.c — GtkNotebook tab management
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include <glib/gi18n.h>
#include <gio/gio.h>
#include <pango/pango.h>
#include "tabs.h"
#include "window.h"
#include "webview.h"
#include "history.h"
#include "bookmarks.h"
#include "adblock.h"
#include "downloads.h"
#include "shortcuts.h"

static void on_title_changed(ToileView *wv, GParamSpec *ps, gpointer data);
static gboolean on_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer data);
#ifdef ENGINE_SOIE
static void on_uri_changed(ToileView *wv, GParamSpec *ps, gpointer data);
static void on_loading_changed(ToileView *wv, GParamSpec *ps, gpointer data);
static void on_nav_changed(ToileView *wv, GParamSpec *ps, gpointer data);
static GtkWidget *on_create(ToileView *wv, const char *uri, gpointer data);
static gboolean on_context_menu(ToileView *wv, GtkMenu *menu,
                                const char *link_uri, const char *image_uri,
                                gpointer data);
#else
static void on_load_changed(WebKitWebView *wv, WebKitLoadEvent event, gpointer data);
static gboolean on_decide_policy(WebKitWebView *wv, WebKitPolicyDecision *decision,
                                 WebKitPolicyDecisionType type, gpointer data);
static WebKitWebView *on_create(WebKitWebView *wv,
                                WebKitNavigationAction *action, gpointer data);
static gboolean on_context_menu(WebKitWebView *wv, WebKitContextMenu *menu,
                                GdkEvent *event, WebKitHitTestResult *hit,
                                gpointer data);
static void on_mouse_target_changed(WebKitWebView *wv, WebKitHitTestResult *hit,
                                    guint modifiers, gpointer data);
#endif

static void tab_add_class(GtkWidget *w, const char *cls)
{
	gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
}

/* Close-button handler: closes the tab the × belongs to — NOT the active one.
 * (tabs_close_current would always remove the visible page, so clicking the ×
 *  on an inactive tab used to close the active tab instead.) */
static void on_tab_close_clicked(GtkButton *btn, gpointer data)
{
	(void)btn;
	ToileTab *tab = data;
	tabs_close_tab(tab->tw, tab);
}

static GtkWidget *make_tab_label(ToileWindow *tw, ToileTab *tab)
{
	(void)tw;
	GtkWidget *box   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	GtkWidget *label = gtk_label_new(_("New Tab"));
	GtkWidget *btn   = window_icon_button("window-close-symbolic", "×");

	tab_add_class(label, "toile-tab-label");
	tab_add_class(btn,   "toile-tab-close");

	gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_label_set_width_chars(GTK_LABEL(label), 16);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 30);

	gtk_box_pack_start(GTK_BOX(box), label, TRUE,  TRUE,  0);
	gtk_box_pack_start(GTK_BOX(box), btn,   FALSE, FALSE, 0);
	gtk_widget_show_all(box);

	g_object_set_data(G_OBJECT(tab->container), "tab-label", label);
	g_signal_connect(btn, "clicked",
	                 G_CALLBACK(on_tab_close_clicked), tab);
	return box;
}

static void on_tab_switch(GtkNotebook *nb, GtkWidget *page,
                          guint page_num, gpointer data)
{
	(void)nb; (void)page_num;
	/* switch-page fires before gtk_notebook_get_current_page() updates,
	 * so we use the provided page widget directly. */
	ToileWindow *tw  = data;
	ToileTab    *tab = g_object_get_data(G_OBJECT(page), "toile-tab");
	if (!tab)
		return;

	const char *uri = webview_get_uri(tab->wv);
	if (uri && strcmp(uri, "toile://home") == 0) {
		gtk_entry_set_text(GTK_ENTRY(tw->urlbar), "");
	} else {
		char *disp = webview_display_uri(uri);
		gtk_entry_set_text(GTK_ENTRY(tw->urlbar), disp);
		g_free(disp);
	}

	gtk_widget_set_sensitive(tw->btn_back,
	                         webview_can_go_back(tab->wv));
	gtk_widget_set_sensitive(tw->btn_fwd,
	                         webview_can_go_forward(tab->wv));

	const char *title = webview_get_title(tab->wv);
	if (!title || *title == '\0')
		title = WIN_TITLE;
	char *wtitle = g_strdup_printf("%s - %s", title, WIN_TITLE);
	gtk_window_set_title(GTK_WINDOW(tw->window), wtitle);
	g_free(wtitle);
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
	webview_find(fd->tab->wv, text, 0);
	if (!text || !*text)
		gtk_label_set_text(GTK_LABEL(fd->count_label), "");
}

static void on_find_prev(GtkButton *btn, gpointer data)
{
	(void)btn;
	FindData *fd = data;
	webview_find(fd->tab->wv, NULL, -1);
}

static void on_find_next(GtkButton *btn, gpointer data)
{
	(void)btn;
	FindData *fd = data;
	webview_find(fd->tab->wv, NULL, 1);
}

static void on_find_close(GtkButton *btn, gpointer data)
{
	(void)btn;
	FindData *fd = data;
	webview_find(fd->tab->wv, NULL, 0);
	gtk_widget_hide(fd->tab->find_bar);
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

	gtk_entry_set_placeholder_text(GTK_ENTRY(tab->find_entry), _("Find…"));
	tab_add_class(tab->find_entry, "toile-find-entry");
	tab_add_class(count_lbl,       "toile-find-count");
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

	webview_find_set_label(tab->wv, count_lbl);

	return bar;
}

/* ── Core tab management ───────────────────────────────────────── */

/* Core: attach an existing scroll+wv pair as a new tab (does not load URL). */
ToileTab *tabs_attach_webview(ToileWindow *tw, GtkWidget *scroll,
                              ToileView *wv)
{
	ToileTab *tab  = g_new0(ToileTab, 1);
	tab->tw        = tw;
	tab->scroll    = scroll;
	tab->wv        = wv;

	/* Wrap scroll + find_bar in an outer GtkBox */
	GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	tab->find_bar = build_find_bar(tab);

	gtk_box_pack_start(GTK_BOX(outer), scroll,        TRUE,  TRUE,  0);
	gtk_box_pack_start(GTK_BOX(outer), tab->find_bar, FALSE, FALSE, 0);

	tab->container = outer;

	GtkWidget *label_box = make_tab_label(tw, tab);
	g_object_set_data_full(G_OBJECT(tab->container), "toile-tab",
	                        tab, g_free);
	g_object_set_data(G_OBJECT(wv), "toile-tab", tab);

	g_signal_connect(wv, "notify::title",   G_CALLBACK(on_title_changed),     tw);
	g_signal_connect(wv, "scroll-event",   G_CALLBACK(on_scroll),            NULL);
	shortcuts_attach_view(scroll, wv);
#ifdef ENGINE_SOIE
	g_signal_connect(wv, "notify::uri",     G_CALLBACK(on_uri_changed),       tw);
	g_signal_connect(wv, "notify::loading", G_CALLBACK(on_loading_changed),   tw);
	g_signal_connect(wv, "notify::can-go-back",
		G_CALLBACK(on_nav_changed), tw);
	g_signal_connect(wv, "notify::can-go-forward",
		G_CALLBACK(on_nav_changed), tw);
	g_signal_connect(wv, "create",          G_CALLBACK(on_create),            tw);
	g_signal_connect(wv, "context-menu",    G_CALLBACK(on_context_menu),      tw);
	downloads_attach_view(tw, wv);
#else
	g_signal_connect(wv, "load-changed",   G_CALLBACK(on_load_changed),      tw);
	g_signal_connect(wv, "decide-policy",  G_CALLBACK(on_decide_policy),     NULL);
	g_signal_connect(wv, "create",         G_CALLBACK(on_create),            tw);
	g_signal_connect(wv, "context-menu",   G_CALLBACK(on_context_menu),      tw);
	g_signal_connect(wv, "mouse-target-changed",
		G_CALLBACK(on_mouse_target_changed), NULL);
#endif

	gtk_notebook_append_page(GTK_NOTEBOOK(tw->notebook),
	                         tab->container, label_box);
	gtk_notebook_set_tab_reorderable(GTK_NOTEBOOK(tw->notebook),
	                                 tab->container, TRUE);
	gtk_widget_show_all(tab->container);
	gtk_widget_hide(tab->find_bar);  /* réalisé mais caché */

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
	ToileView *wv;
#ifdef ENGINE_SOIE
	GtkWidget *scroll = tw->is_private
		? webview_new_private(&wv)
		: webview_new(&wv);
#else
	GtkWidget *scroll = tw->private_ctx
		? webview_new_with_ctx(tw->private_ctx, &wv)
		: webview_new(&wv);
#endif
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

void tabs_close_tab(ToileWindow *tw, ToileTab *tab)
{
	if (!tab)
		return;
	int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(tw->notebook));
	if (n <= 1) {
		gtk_widget_destroy(tw->window);
		return;
	}
	int idx = gtk_notebook_page_num(GTK_NOTEBOOK(tw->notebook),
	                                tab->container);
	if (idx >= 0)
		gtk_notebook_remove_page(GTK_NOTEBOOK(tw->notebook), idx);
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

ToileView *tabs_current_wv(ToileWindow *tw)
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
	webview_find(tab->wv, NULL, 0);
	gtk_widget_hide(tab->find_bar);
}

/* --- Web view signal handlers ------------------------------------------ */

#ifndef ENGINE_SOIE
/* Hovering a link → speculatively resolve its host's DNS so the connection
 * is warm by the time the user clicks. Mirrors Brave/Chrome preconnect.
 * Deduplicated per-view to avoid re-resolving the same host repeatedly. */
static void on_mouse_target_changed(WebKitWebView *wv, WebKitHitTestResult *hit,
                                    guint modifiers, gpointer data)
{
	(void)modifiers; (void)data;
	if (!hit || !webkit_hit_test_result_context_is_link(hit))
		return;
	const char *uri = webkit_hit_test_result_get_link_uri(hit);
	if (!uri)
		return;

	const char *p = strstr(uri, "://");
	if (!p)
		return;            /* mailto:, javascript:, fragments… */
	p += 3;
	const char *end = p;
	while (*end && *end != '/' && *end != ':' && *end != '?' && *end != '#')
		end++;
	if (end == p)
		return;
	char *host = g_strndup(p, end - p);

	const char *last = g_object_get_data(G_OBJECT(wv), "toile-prefetch-host");
	if (last && strcmp(last, host) == 0) {
		g_free(host);
		return;
	}
	g_object_set_data_full(G_OBJECT(wv), "toile-prefetch-host",
	                       g_strdup(host), g_free);
	webkit_web_context_prefetch_dns(webkit_web_view_get_context(wv), host);
	g_free(host);
}

static gboolean on_decide_policy(WebKitWebView *wv,
                                 WebKitPolicyDecision *decision,
                                 WebKitPolicyDecisionType type,
                                 gpointer data)
{
	(void)wv; (void)data;

	/* Adblock — block navigation to blocked domains */
	if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) {
		WebKitNavigationPolicyDecision *nav =
			WEBKIT_NAVIGATION_POLICY_DECISION(decision);
		WebKitNavigationAction *action =
			webkit_navigation_policy_decision_get_navigation_action(nav);
		WebKitURIRequest *req =
			webkit_navigation_action_get_request(action);
		const char *uri = webkit_uri_request_get_uri(req);
		if (adblock_should_block(uri)) {
			webkit_policy_decision_ignore(decision);
			return TRUE;
		}
	}

	/* Download — trigger for non-displayable MIME types */
	if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) {
		WebKitResponsePolicyDecision *resp =
			WEBKIT_RESPONSE_POLICY_DECISION(decision);
		if (!webkit_response_policy_decision_is_mime_type_supported(resp)) {
			webkit_policy_decision_download(decision);
			return TRUE;
		}
	}
	return FALSE;
}
#endif

/* Ctrl+mouse-wheel → zoom the page in/out, like Firefox/Chrome.
 * Without Ctrl we let the event through so the page scrolls normally. */
static gboolean on_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer data)
{
	(void)data;
	if (!(ev->state & GDK_CONTROL_MASK))
		return FALSE;

	double step = 0.0;
	switch (ev->direction) {
	case GDK_SCROLL_UP:     step =  0.1; break;
	case GDK_SCROLL_DOWN:   step = -0.1; break;
	case GDK_SCROLL_SMOOTH:
		if      (ev->delta_y < 0) step =  0.1;
		else if (ev->delta_y > 0) step = -0.1;
		break;
	default:                break;
	}
	if (step == 0.0)
		return TRUE;

	ToileView *wv = (ToileView *)w;
	double zoom = webview_get_zoom(wv) + step;
	if (zoom > 3.0) zoom = 3.0;
	if (zoom < 0.5) zoom = 0.5;
	webview_set_zoom(wv, zoom);
	return TRUE;   /* consume — don't scroll the page */
}

static void on_title_changed(ToileView *wv, GParamSpec *ps, gpointer data)
{
	(void)ps;
	ToileWindow *tw = data;

	const char *title = webview_get_title(wv);
	if (!title || *title == '\0')
		title = WIN_TITLE;

	/* Update tab label — O(1) via back-pointer stored in the webview */
	ToileTab *t = g_object_get_data(G_OBJECT(wv), "toile-tab");
	if (t) {
		GtkWidget *lbl = g_object_get_data(G_OBJECT(t->container), "tab-label");
		if (lbl)
			gtk_label_set_text(GTK_LABEL(lbl), title);
	}

	if (wv != tabs_current_wv(tw))
		return;

	char *wtitle = g_strdup_printf("%s - %s", title, WIN_TITLE);
	gtk_window_set_title(GTK_WINDOW(tw->window), wtitle);
	g_free(wtitle);
}

/* URL bar follows the current tab's address */
static void tab_sync_uri(ToileWindow *tw, ToileView *wv)
{
	const char *uri = webview_get_uri(wv);
	if (uri) {
		if (strcmp(uri, "toile://home") == 0) {
			gtk_entry_set_text(GTK_ENTRY(tw->urlbar), "");
		} else {
			char *disp = webview_display_uri(uri);
			gtk_entry_set_text(GTK_ENTRY(tw->urlbar), disp);
			g_free(disp);
		}
	}
}

/* Refresh back/forward sensitivity once navigation completes */
static void tab_load_finished(ToileWindow *tw, ToileView *wv)
{
	gtk_widget_set_sensitive(tw->btn_back,
	                         webview_can_go_back(wv));
	gtk_widget_set_sensitive(tw->btn_fwd,
	                         webview_can_go_forward(wv));
	/* Record in history — skip private windows */
	if (!tw->is_private) {
		const char *title = webview_get_title(wv);
		history_add(webview_get_uri(wv), title);
	}
}

#ifdef ENGINE_SOIE
static void on_uri_changed(ToileView *wv, GParamSpec *ps, gpointer data)
{
	(void)ps;
	ToileWindow *tw = data;
	if (wv == tabs_current_wv(tw))
		tab_sync_uri(tw, wv);
}

static void on_loading_changed(ToileView *wv, GParamSpec *ps, gpointer data)
{
	(void)ps;
	ToileWindow *tw = data;
	if (wv == tabs_current_wv(tw) && !soie_view_is_loading(wv))
		tab_load_finished(tw, wv);
}

/* toile:// pages load at once, without a loading change: follow the
 * history state itself for the back/forward buttons. */
static void on_nav_changed(ToileView *wv, GParamSpec *ps, gpointer data)
{
	(void)ps;
	ToileWindow *tw = data;
	if (wv != tabs_current_wv(tw))
		return;
	gtk_widget_set_sensitive(tw->btn_back,
	                         webview_can_go_back(wv));
	gtk_widget_set_sensitive(tw->btn_fwd,
	                         webview_can_go_forward(wv));
}

/* target=_blank, window.open() on a click, middle or Ctrl+click on a link:
 * a new tab whose view Soie loads uri into once we return it. */
static GtkWidget *on_create(ToileView *wv, const char *uri, gpointer data)
{
	(void)wv; (void)uri;
	ToileWindow *tw = data;
	ToileView *new_wv;
	GtkWidget *scroll = tw->is_private
		? webview_new_private(&new_wv)
		: webview_new(&new_wv);
	tabs_attach_webview(tw, scroll, new_wv);
	return GTK_WIDGET(new_wv);
}

/* Context menu items: the link URI rides on the item. */
static void on_menu_newtab(GtkMenuItem *item, gpointer data)
{
	tabs_new_tab(data, g_object_get_data(G_OBJECT(item), "toile-uri"));
}

/* From a private window, the new window is private too. */
static void on_menu_newwin(GtkMenuItem *item, gpointer data)
{
	ToileWindow *tw = data;
	const char *uri = g_object_get_data(G_OBJECT(item), "toile-uri");
	if (tw->is_private)
		window_new_private(uri);
	else
		window_new(uri);
}

static void on_menu_bookmark(GtkMenuItem *item, gpointer data)
{
	(void)item;
	ToileWindow *tw = data;
	if (tw->is_private)
		return;
	ToileView *wv = tabs_current_wv(tw);
	if (!wv) return;
	const char *uri = webview_get_uri(wv);
	if (uri)
		bookmarks_add(uri, webview_get_title(wv));
}

static void on_menu_screenshot(GtkMenuItem *item, gpointer data)
{
	(void)item;
	window_screenshot(data);
}

static void menu_add(GtkMenu *menu, GtkWidget *item, gboolean top)
{
	gtk_widget_show(item);
	if (top)
		gtk_menu_shell_prepend(GTK_MENU_SHELL(menu), item);
	else
		gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
}

/* Soie's stock menu (Back, Forward, Reload, Copy Link/Image Address, Paste)
 * plus, like the WebKit one: link → new tab/window on top, and
 * "Bookmark This Page" and "Save Screenshot" at the end. */
static gboolean on_context_menu(ToileView *wv, GtkMenu *menu,
                                const char *link_uri, const char *image_uri,
                                gpointer data)
{
	(void)wv; (void)image_uri;
	ToileWindow *tw = data;

	if (link_uri && *link_uri) {
		GtkWidget *nw = gtk_menu_item_new_with_label(_("Open in New Window"));
		GtkWidget *nt = gtk_menu_item_new_with_label(_("Open in New Tab"));
		g_object_set_data_full(G_OBJECT(nw), "toile-uri",
		                       g_strdup(link_uri), g_free);
		g_object_set_data_full(G_OBJECT(nt), "toile-uri",
		                       g_strdup(link_uri), g_free);
		g_signal_connect(nw, "activate", G_CALLBACK(on_menu_newwin), tw);
		g_signal_connect(nt, "activate", G_CALLBACK(on_menu_newtab), tw);
		menu_add(menu, gtk_separator_menu_item_new(), TRUE);
		menu_add(menu, nw, TRUE);
		menu_add(menu, nt, TRUE);
	}

	GtkWidget *bm = gtk_menu_item_new_with_label(_("Bookmark This Page"));
	g_signal_connect(bm, "activate", G_CALLBACK(on_menu_bookmark), tw);
	menu_add(menu, gtk_separator_menu_item_new(), FALSE);
	menu_add(menu, bm, FALSE);

	GtkWidget *shot = gtk_menu_item_new_with_label(_("Save Screenshot"));
	g_signal_connect(shot, "activate", G_CALLBACK(on_menu_screenshot), tw);
	menu_add(menu, shot, FALSE);
	return FALSE;   /* let Soie show the menu */
}
#else
/* load-changed fires at every navigation step (started, redirected,
 * committed, finished) — more reliable than notify::uri in webkit2gtk 2.50. */
static void on_load_changed(WebKitWebView *wv, WebKitLoadEvent event,
                            gpointer data)
{
	ToileWindow *tw = data;
	if (wv != tabs_current_wv(tw))
		return;

	tab_sync_uri(tw, wv);
	if (event == WEBKIT_LOAD_FINISHED)
		tab_load_finished(tw, wv);
}

/* Called when WebKit wants to open a new window (target=_blank,
 * JS window.open). Must use webkit_web_view_new_with_related_view() so the
 * new view shares the same process — avoids C++ assertion on WindowFeatures. */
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
	if (tw->is_private)
		return;
	WebKitWebView *wv = tabs_current_wv(tw);
	if (!wv) return;
	const char *uri   = webview_get_uri(wv);
	const char *title = webview_get_title(wv);
	if (uri)
		bookmarks_add(uri, title);
}

/* GAction activate callback — screenshot of the visible page. */
static void on_shot_activate(GSimpleAction *act, GVariant *param, gpointer data)
{
	(void)act; (void)param;
	window_screenshot(data);
}

/* GAction activate: open a link in a new tab. */
static void on_newtab_activate(GSimpleAction *act, GVariant *param,
                                gpointer data)
{
	(void)act;
	ToileWindow *tw = data;
	const char *uri = g_variant_get_string(param, NULL);
	if (uri)
		tabs_new_tab(tw, uri);
}

/* GAction activate: open a link in a new window.
 * If triggered from a private window, open a private window. */
static void on_newwin_activate(GSimpleAction *act, GVariant *param,
                                gpointer data)
{
	(void)act;
	ToileWindow *tw = data;
	const char *uri = g_variant_get_string(param, NULL);
	if (!uri) return;
	if (tw && tw->is_private)
		window_new_private(uri);
	else
		window_new(uri);
}

/* Remove a stock item from the context menu by action type.
 * Returns TRUE if found and removed. */
static gboolean menu_remove_stock(WebKitContextMenu *menu,
                                  WebKitContextMenuAction action)
{
	GList *items = webkit_context_menu_get_items(menu);
	for (GList *l = items; l; l = l->next) {
		WebKitContextMenuItem *item = WEBKIT_CONTEXT_MENU_ITEM(l->data);
		if (webkit_context_menu_item_get_stock_action(item) == action) {
			webkit_context_menu_remove(menu, item);
			return TRUE;
		}
	}
	return FALSE;
}

/* Add navigation items, "Bookmark This Page" and "Save Screenshot" to
 * WebKit's default context menu.
 * Returns FALSE so WebKit still shows its default items.
 * No custom GtkMenu popup — that was the source of the earlier crash. */
static gboolean on_context_menu(WebKitWebView *wv, WebKitContextMenu *menu,
                                GdkEvent *event, WebKitHitTestResult *hit,
                                gpointer data)
{
	(void)wv; (void)event;
	ToileWindow *tw = data;

	if (!menu) return FALSE;

	/* Remove default "Open in New Window" items — they call
	 * webkit_web_view_new() internally and crash with a C++ assertion
	 * on WindowFeatures. Our own custom items replace them. */
	menu_remove_stock(menu, WEBKIT_CONTEXT_MENU_ACTION_OPEN_LINK_IN_NEW_WINDOW);
	menu_remove_stock(menu, WEBKIT_CONTEXT_MENU_ACTION_OPEN_FRAME_IN_NEW_WINDOW);

	/* Remove default "Open Link" — opens in the current tab, which a plain
	 * left-click already does, so it's redundant. Our "Open in New Tab" /
	 * "Open in New Window" items cover the useful cases. */
	menu_remove_stock(menu, WEBKIT_CONTEXT_MENU_ACTION_OPEN_LINK);

	/* If right-clicked on a link, offer tab/window options */
	if (hit) {
		const char *link_uri = webkit_hit_test_result_get_link_uri(hit);
		if (link_uri && *link_uri) {
			GVariant *target = g_variant_ref_sink(
				g_variant_new_string(link_uri));

			GSimpleAction *nt = g_simple_action_new(
				"new-tab", G_VARIANT_TYPE_STRING);
			g_simple_action_set_enabled(nt, TRUE);
			g_signal_connect(nt, "activate",
				G_CALLBACK(on_newtab_activate), tw);

			GSimpleAction *nw = g_simple_action_new(
				"new-win", G_VARIANT_TYPE_STRING);
			g_simple_action_set_enabled(nw, TRUE);
			g_signal_connect(nw, "activate",
				G_CALLBACK(on_newwin_activate), tw);

			/* Insert at the top so our link actions sit above
			 * WebKit's stock "Copy Link Address" etc. */
			webkit_context_menu_insert(menu,
				webkit_context_menu_item_new_from_gaction(
					G_ACTION(nt), _("Open in New Tab"), target), 0);
			webkit_context_menu_insert(menu,
				webkit_context_menu_item_new_from_gaction(
					G_ACTION(nw), _("Open in New Window"), target), 1);
			g_variant_unref(target);
			g_object_unref(nt);
			g_object_unref(nw);
		}
	}

	GSimpleAction *act = g_simple_action_new("bookmark-page", NULL);
	g_simple_action_set_enabled(act, TRUE);
	g_signal_connect(act, "activate", G_CALLBACK(on_bmark_activate), tw);

	webkit_context_menu_append(menu, webkit_context_menu_item_new_separator());
	webkit_context_menu_append(menu,
		webkit_context_menu_item_new_from_gaction(
			G_ACTION(act), _("Bookmark This Page"), NULL));

	GSimpleAction *shot = g_simple_action_new("screenshot", NULL);
	g_signal_connect(shot, "activate", G_CALLBACK(on_shot_activate), tw);
	webkit_context_menu_append(menu,
		webkit_context_menu_item_new_from_gaction(
			G_ACTION(shot), _("Save Screenshot"), NULL));

	g_object_unref(act);
	g_object_unref(shot);
	return FALSE; /* let WebKit display the menu */
}
#endif
