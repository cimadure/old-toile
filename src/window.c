/* window.c — main window, layout, toolbar, urlbar
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib/gi18n.h>
#include "window.h"
#include "tabs.h"
#include "webview.h"
#include "shortcuts.h"
#include "prefs.h"
#include "bookmarks.h"
#include "history.h"
#include "downloads.h"
#include "scheme.h"

#ifndef PREFIX
#define PREFIX "/usr/local"
#endif

/* Load data/style.css (dev) or $(PREFIX)/share/toile/style.css (installed). */
static void load_css(void)
{
	GtkCssProvider *css = gtk_css_provider_new();
	GError *err = NULL;

	char *path = webview_find_data_file("style.css");
	if (!gtk_css_provider_load_from_path(css, path, &err)) {
		g_warning("toile: style.css not found: %s", err->message);
		g_clear_error(&err);
	}
	g_free(path);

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
	ToileView *wv = tabs_current_wv(tw);
	if (wv)
		webview_load_uri(wv, uri);
	g_free(uri);
}

static void on_urlbar_changed(GtkEditable *editable, gpointer data);

/* Set the urlbar text without triggering the search-completion debounce
 * (which would otherwise pop a completion list on mere focus). */
static void urlbar_set_text_quiet(ToileWindow *tw, const char *text)
{
	g_signal_handlers_block_by_func(tw->urlbar, on_urlbar_changed, tw);
	gtk_entry_set_text(GTK_ENTRY(tw->urlbar), text);
	g_signal_handlers_unblock_by_func(tw->urlbar, on_urlbar_changed, tw);
}

/* On focus, reveal the full URI (scheme included) so the user can copy or edit
 * the real address; on blur, collapse back to the cleaned display form. */
static gboolean on_urlbar_focus_in(GtkWidget *w, GdkEventFocus *ev, gpointer data)
{
	(void)w; (void)ev;
	ToileWindow *tw = data;
	ToileView *wv = tabs_current_wv(tw);
	if (!wv)
		return FALSE;
	const char *uri = webview_get_uri(wv);
	if (uri && strcmp(uri, "toile://home") != 0)
		urlbar_set_text_quiet(tw, uri);
	return FALSE;
}

static gboolean on_urlbar_focus_out(GtkWidget *w, GdkEventFocus *ev, gpointer data)
{
	(void)w; (void)ev;
	ToileWindow *tw = data;
	ToileView *wv = tabs_current_wv(tw);
	if (!wv)
		return FALSE;
	const char *uri = webview_get_uri(wv);
	if (uri && strcmp(uri, "toile://home") == 0) {
		urlbar_set_text_quiet(tw, "");
	} else {
		char *disp = webview_display_uri(uri);
		urlbar_set_text_quiet(tw, disp);
		g_free(disp);
	}
	return FALSE;
}

static void on_btn_back(GtkButton *btn, gpointer data)
{
	(void)btn;
	ToileWindow *tw = data;
	ToileView *wv = tabs_current_wv(tw);
	if (wv && webview_can_go_back(wv))
		webview_go_back(wv);
}

static void on_btn_fwd(GtkButton *btn, gpointer data)
{
	(void)btn;
	ToileWindow *tw = data;
	ToileView *wv = tabs_current_wv(tw);
	if (wv && webview_can_go_forward(wv))
		webview_go_forward(wv);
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
	ToileView *wv = tabs_current_wv(tw);
	if (wv)
		webview_reload(wv);
}

static void on_menu_page(GtkMenuItem *item, gpointer data)
{
	ToileWindow *tw = data;
	ToileView *wv = tabs_current_wv(tw);
	if (wv)
		webview_load_uri(wv, g_object_get_data(G_OBJECT(item), "uri"));
}

static void on_menu_quit(GtkMenuItem *item, gpointer data)
{
	(void)item;
	(void)data;
	window_quit();
}

void window_quit(void)
{
	/* destroying a window takes its menus and popups along: hold a
	 * ref on each toplevel while walking the list */
	GList *wins = gtk_window_list_toplevels(), *l;
	g_list_foreach(wins, (GFunc)g_object_ref, NULL);
	for (l = wins; l; l = l->next)
		if (g_object_get_data(G_OBJECT(l->data), "toile-window"))
			gtk_widget_destroy(l->data);
	g_list_free_full(wins, g_object_unref);
}

GtkWidget *window_icon_button(const char *icon, const char *glyph)
{
	if (gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), icon))
		return gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_BUTTON);
	return gtk_button_new_with_label(glyph);
}

static GtkWidget *menu_item(GtkWidget *menu, const char *label,
                            guint key, GCallback cb, gpointer data)
{
	GtkWidget *item = gtk_menu_item_new_with_label(label);
	if (key)
		gtk_accel_label_set_accel(
			GTK_ACCEL_LABEL(gtk_bin_get_child(GTK_BIN(item))),
			key, GDK_CONTROL_MASK);
	g_signal_connect(item, "activate", cb, data);
	gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
	return item;
}

/* ☰ menu: Settings, About, Quit */
static GtkWidget *build_menu_button(ToileWindow *tw)
{
	GtkWidget *btn  = gtk_menu_button_new();
	GtkWidget *menu = gtk_menu_new();
	GtkWidget *item;

	if (gtk_icon_theme_has_icon(gtk_icon_theme_get_default(),
	                            "open-menu-symbolic"))
		gtk_button_set_image(GTK_BUTTON(btn), gtk_image_new_from_icon_name(
			"open-menu-symbolic", GTK_ICON_SIZE_BUTTON));
	else
		gtk_button_set_label(GTK_BUTTON(btn), "☰");

	item = menu_item(menu, _("Settings"), 0, G_CALLBACK(on_menu_page), tw);
	g_object_set_data(G_OBJECT(item), "uri", "toile://admin");
	item = menu_item(menu, _("About"), 0, G_CALLBACK(on_menu_page), tw);
	g_object_set_data(G_OBJECT(item), "uri", "toile://about");
	gtk_menu_shell_append(GTK_MENU_SHELL(menu),
	                      gtk_separator_menu_item_new());
	menu_item(menu, _("Quit"), GDK_KEY_q, G_CALLBACK(on_menu_quit), NULL);
	gtk_widget_show_all(menu);

	gtk_menu_button_set_popup(GTK_MENU_BUTTON(btn), menu);
	return btn;
}

static void on_btn_private(GtkButton *btn, gpointer data)
{
	(void)btn; (void)data;
	window_new_private(NULL);
}

/* ── Bookmarks popover ─────────────────────────────────────────── */

typedef struct {
	ToileWindow *tw;
	char        *url;
} BmRowData;

static void on_bm_row_activated(GtkListBox *box, GtkListBoxRow *row,
                                gpointer data)
{
	(void)box;
	ToileWindow *tw = data;
	BmRowData *rd = g_object_get_data(G_OBJECT(row), "bm-row-data");
	if (rd) {
		char *uri = webview_clean_uri(rd->url);
		ToileView *wv = tabs_current_wv(tw);
		if (wv)
			webview_load_uri(wv, uri);
		g_free(uri);
	}
	if (tw->popover_bmarks)
		gtk_popover_popdown(GTK_POPOVER(tw->popover_bmarks));
}

static gboolean rebuild_bm_popover(gpointer data)
{
	window_bookmarks_show(data);
	return G_SOURCE_REMOVE;
}

static void on_bm_remove(GtkButton *btn, gpointer data)
{
	(void)btn;
	BmRowData *rd = data;
	bookmarks_remove(rd->url);
	g_idle_add(rebuild_bm_popover, rd->tw);
}

static void bm_row_data_free(gpointer data)
{
	BmRowData *rd = data;
	g_free(rd->url);
	g_free(rd);
}

void window_bookmarks_show(ToileWindow *tw)
{
	if (tw->popover_bmarks && !bookmarks_take_changed()) {
		gtk_popover_popup(GTK_POPOVER(tw->popover_bmarks));
		return;
	}
	if (tw->popover_bmarks)
		gtk_widget_destroy(tw->popover_bmarks);

	GtkWidget *popover = gtk_popover_new(tw->btn_bmarks);
	add_class(popover, "toile-popover");
	tw->popover_bmarks = popover;

	GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *title_lbl = gtk_label_new(_("Bookmarks"));
	add_class(title_lbl, "toile-popover-title");
	gtk_label_set_xalign(GTK_LABEL(title_lbl), 0.0f);
	gtk_box_pack_start(GTK_BOX(vbox), title_lbl, FALSE, FALSE, 0);

	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
	                               GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_widget_set_size_request(scroll, 420, 420);

	GtkWidget *listbox = gtk_list_box_new();
	add_class(listbox, "toile-listbox");
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(listbox),
	                                GTK_SELECTION_NONE);
	g_signal_connect(listbox, "row-activated",
	                 G_CALLBACK(on_bm_row_activated), tw);

	GList *bmarks = bookmarks_list();
	for (GList *l = bmarks; l; l = l->next) {
		ToileBookmark *b = l->data;

		GtkWidget *row_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
		add_class(row_box, "toile-sidebar-row");

		GtkWidget *info = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
		GtkWidget *lbl_title = gtk_label_new(
			b->title && *b->title ? b->title : b->url);
		GtkWidget *lbl_url   = gtk_label_new(b->url);
		add_class(lbl_title, "toile-row-title");
		add_class(lbl_url,   "toile-row-url");
		gtk_label_set_ellipsize(GTK_LABEL(lbl_title), PANGO_ELLIPSIZE_END);
		gtk_label_set_ellipsize(GTK_LABEL(lbl_url),   PANGO_ELLIPSIZE_END);
		gtk_label_set_width_chars(GTK_LABEL(lbl_title), 32);
		gtk_label_set_max_width_chars(GTK_LABEL(lbl_title), 32);
		gtk_label_set_width_chars(GTK_LABEL(lbl_url), 32);
		gtk_label_set_max_width_chars(GTK_LABEL(lbl_url),   32);
		gtk_label_set_xalign(GTK_LABEL(lbl_title), 0.0f);
		gtk_label_set_xalign(GTK_LABEL(lbl_url),   0.0f);
		gtk_box_pack_start(GTK_BOX(info), lbl_title, FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(info), lbl_url,   FALSE, FALSE, 0);

		GtkWidget *rm_btn = gtk_button_new_with_label("×");
		add_class(rm_btn, "toile-btn");
		gtk_button_set_relief(GTK_BUTTON(rm_btn), GTK_RELIEF_NONE);

		BmRowData *rd = g_new0(BmRowData, 1);
		rd->tw  = tw;
		rd->url = g_strdup(b->url);
		g_signal_connect(rm_btn, "clicked", G_CALLBACK(on_bm_remove), rd);

		gtk_box_pack_start(GTK_BOX(row_box), info,   TRUE,  TRUE,  0);
		gtk_box_pack_end  (GTK_BOX(row_box), rm_btn, FALSE, FALSE, 0);

		GtkWidget *list_row = gtk_list_box_row_new();
		g_object_set_data_full(G_OBJECT(list_row), "bm-row-data", rd,
		                       bm_row_data_free);
		gtk_container_add(GTK_CONTAINER(list_row), row_box);
		gtk_list_box_insert(GTK_LIST_BOX(listbox), list_row, -1);
	}

	gtk_container_add(GTK_CONTAINER(scroll), listbox);
	gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(popover), vbox);
	gtk_widget_show_all(popover);
	gtk_popover_popup(GTK_POPOVER(popover));
}

static void on_btn_bmarks(GtkButton *btn, gpointer data)
{
	(void)btn;
	window_bookmarks_show(data);
}

/* ── History popover ───────────────────────────────────────────── */

static void on_hist_row_activated(GtkListBox *box, GtkListBoxRow *row,
                                  gpointer data)
{
	(void)box;
	ToileWindow *tw = data;
	const char *url = g_object_get_data(G_OBJECT(row), "hist-url");
	if (url) {
		char *uri = webview_clean_uri(url);
		ToileView *wv = tabs_current_wv(tw);
		if (wv)
			webview_load_uri(wv, uri);
		g_free(uri);
	}
	GtkWidget *pop = g_object_get_data(G_OBJECT(tw->window), "hist-popover");
	if (pop)
		gtk_popover_popdown(GTK_POPOVER(pop));
}

void window_history_show(ToileWindow *tw)
{
	GtkWidget *old = g_object_get_data(G_OBJECT(tw->window), "hist-popover");
	if (old && !history_take_changed()) {
		gtk_popover_popup(GTK_POPOVER(old));
		return;
	}
	if (old)
		gtk_widget_destroy(old);

	GtkWidget *popover = gtk_popover_new(tw->urlbar);
	add_class(popover, "toile-popover");
	g_object_set_data(G_OBJECT(tw->window), "hist-popover", popover);

	GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *title_lbl = gtk_label_new(_("History"));
	add_class(title_lbl, "toile-popover-title");
	gtk_label_set_xalign(GTK_LABEL(title_lbl), 0.0f);
	gtk_box_pack_start(GTK_BOX(vbox), title_lbl, FALSE, FALSE, 0);

	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
	                               GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_widget_set_size_request(scroll, 420, 500);

	GtkWidget *listbox = gtk_list_box_new();
	add_class(listbox, "toile-listbox");
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(listbox),
	                                GTK_SELECTION_NONE);
	g_signal_connect(listbox, "row-activated",
	                 G_CALLBACK(on_hist_row_activated), tw);

	GList *entries = history_recent(50);
	for (GList *l = entries; l; l = l->next) {
		ToileHistEntry *e = l->data;

		GtkWidget *row_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
		add_class(row_box, "toile-sidebar-row");

		GtkWidget *lbl_title = gtk_label_new(
			e->title && *e->title ? e->title : e->url);
		GtkWidget *lbl_url   = gtk_label_new(e->url);
		add_class(lbl_title, "toile-row-title");
		add_class(lbl_url,   "toile-row-url");
		gtk_label_set_ellipsize(GTK_LABEL(lbl_title), PANGO_ELLIPSIZE_END);
		gtk_label_set_ellipsize(GTK_LABEL(lbl_url),   PANGO_ELLIPSIZE_END);
		gtk_label_set_width_chars(GTK_LABEL(lbl_title), 36);
		gtk_label_set_max_width_chars(GTK_LABEL(lbl_title), 36);
		gtk_label_set_width_chars(GTK_LABEL(lbl_url), 36);
		gtk_label_set_max_width_chars(GTK_LABEL(lbl_url),   36);
		gtk_label_set_xalign(GTK_LABEL(lbl_title), 0.0f);
		gtk_label_set_xalign(GTK_LABEL(lbl_url),   0.0f);
		gtk_box_pack_start(GTK_BOX(row_box), lbl_title, FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(row_box), lbl_url,   FALSE, FALSE, 0);

		GtkWidget *list_row = gtk_list_box_row_new();
		g_object_set_data_full(G_OBJECT(list_row), "hist-url",
		                       g_strdup(e->url), g_free);
		gtk_container_add(GTK_CONTAINER(list_row), row_box);
		gtk_list_box_insert(GTK_LIST_BOX(listbox), list_row, -1);
	}
	g_list_free(entries);

	gtk_container_add(GTK_CONTAINER(scroll), listbox);
	gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(popover), vbox);
	gtk_widget_show_all(popover);
	gtk_popover_popup(GTK_POPOVER(popover));
}

/* ── URL completion ────────────────────────────────────────────── */

static gboolean on_completion_match_selected(GtkEntryCompletion *comp,
                                             GtkTreeModel *model,
                                             GtkTreeIter *iter,
                                             gpointer data)
{
	(void)comp;
	ToileWindow *tw = data;
	char *url = NULL;
	gtk_tree_model_get(model, iter, 1, &url, -1);
	if (url) {
		ToileView *wv = tabs_current_wv(tw);
		if (wv)
			webview_load_uri(wv, url);
		g_free(url);
	}
	return TRUE;
}

static guint urlbar_debounce_id = 0;

static gboolean do_urlbar_search(gpointer data)
{
	ToileWindow *tw   = data;
	urlbar_debounce_id = 0;

	const char *text = gtk_entry_get_text(GTK_ENTRY(tw->urlbar));
	if (!text || strlen(text) < 2)
		return G_SOURCE_REMOVE;

	GtkListStore *store = GTK_LIST_STORE(
		gtk_entry_completion_get_model(tw->url_completion));
	gtk_list_store_clear(store);

	GList *results = history_search(text, 8);
	for (GList *l = results; l; l = l->next) {
		ToileHistEntry *e = l->data;
		char *display = g_strdup_printf("%s - %s",
		    e->title && *e->title ? e->title : e->url, e->url);
		GtkTreeIter iter;
		gtk_list_store_append(store, &iter);
		gtk_list_store_set(store, &iter, 0, display, 1, e->url, -1);
		g_free(display);
	}
	g_list_free(results);
	return G_SOURCE_REMOVE;
}

static void on_urlbar_changed(GtkEditable *editable, gpointer data)
{
	(void)editable;
	if (urlbar_debounce_id)
		g_source_remove(urlbar_debounce_id);
	urlbar_debounce_id = g_timeout_add(100, do_urlbar_search, data);
}

static void setup_url_completion(ToileWindow *tw)
{
	GtkListStore *store = gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_STRING);
	tw->url_completion  = gtk_entry_completion_new();
	gtk_entry_completion_set_model(tw->url_completion, GTK_TREE_MODEL(store));
	g_object_unref(store);
	gtk_entry_completion_set_text_column(tw->url_completion, 0);
	gtk_entry_completion_set_minimum_key_length(tw->url_completion, 2);
	gtk_entry_set_completion(GTK_ENTRY(tw->urlbar), tw->url_completion);

	g_signal_connect(tw->url_completion, "match-selected",
	                 G_CALLBACK(on_completion_match_selected), tw);
	g_signal_connect(tw->urlbar, "changed",
	                 G_CALLBACK(on_urlbar_changed), tw);
}

/* ── Downloads bar ─────────────────────────────────────────────── */

GtkWidget *build_downloads_bar(void)
{
	GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_style_context_add_class(gtk_widget_get_style_context(bar),
	                            "toile-dl-bar");

	/* Header row */
	GtkWidget *header  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	GtkWidget *hdr_lbl = gtk_label_new(_("Downloads"));
	gtk_label_set_xalign(GTK_LABEL(hdr_lbl), 0.0f);
	gtk_box_pack_start(GTK_BOX(header), hdr_lbl, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(bar), header, FALSE, FALSE, 0);

	/* Download list */
	GtkWidget *dl_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	g_object_set_data(G_OBJECT(bar), "dl-list", dl_list);
	gtk_box_pack_start(GTK_BOX(bar), dl_list, FALSE, FALSE, 0);

	return bar;
}

/* ── Toolbar ───────────────────────────────────────────────────── */

static GtkWidget *build_toolbar(ToileWindow *tw)
{
	GtkWidget *bar = gtk_header_bar_new();
	add_class(bar, "toile-toolbar");
	gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(bar), TRUE);
	gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(bar), FALSE);
	/* Force minimize/maximize/close on the right regardless of the
	 * desktop's gtk-decoration-layout setting. */
	gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(bar),
	                                     ":minimize,maximize,close");

	/* The theme's symbolic icons, a Unicode glyph when one is missing */
	tw->btn_back    = window_icon_button("go-previous-symbolic", "←");
	tw->btn_fwd     = window_icon_button("go-next-symbolic", "→");
	tw->btn_reload  = window_icon_button("view-refresh-symbolic", "↻");
	tw->urlbar      = gtk_entry_new();
	tw->btn_bmarks  = window_icon_button("starred-symbolic", "★");
	tw->btn_private = window_icon_button("user-not-tracked-symbolic", "◌");
	tw->btn_menu    = build_menu_button(tw);

	add_class(tw->btn_back,     "toile-btn");
	add_class(tw->btn_fwd,      "toile-btn");
	add_class(tw->btn_reload,   "toile-btn");
	add_class(tw->urlbar,       "toile-urlbar");
	add_class(tw->btn_bmarks,   "toile-btn");
	add_class(tw->btn_private,  "toile-btn");
	add_class(tw->btn_menu,     "toile-btn");

	gtk_button_set_relief(GTK_BUTTON(tw->btn_back),     GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(tw->btn_fwd),      GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(tw->btn_reload),   GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(tw->btn_bmarks),   GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(tw->btn_private),  GTK_RELIEF_NONE);
	gtk_button_set_relief(GTK_BUTTON(tw->btn_menu),     GTK_RELIEF_NONE);

	gtk_widget_set_tooltip_text(tw->btn_back,     _("Back (Ctrl+Left)"));
	gtk_widget_set_tooltip_text(tw->btn_fwd,      _("Forward (Ctrl+Right)"));
	gtk_widget_set_tooltip_text(tw->btn_reload,   _("Reload (F5)"));
	gtk_widget_set_tooltip_text(tw->urlbar,       _("Address bar (Ctrl+L)"));
	gtk_widget_set_tooltip_text(tw->btn_bmarks,   _("Bookmarks (Ctrl+B)"));
	gtk_widget_set_tooltip_text(tw->btn_private,  _("Private window (Ctrl+Shift+N)"));
	gtk_widget_set_tooltip_text(tw->btn_menu,     _("Menu"));

	gtk_entry_set_placeholder_text(GTK_ENTRY(tw->urlbar), _("Search or URL…"));
	gtk_entry_set_width_chars(GTK_ENTRY(tw->urlbar),     30);
	gtk_entry_set_max_width_chars(GTK_ENTRY(tw->urlbar), 60);

	g_signal_connect(tw->btn_back,   "clicked", G_CALLBACK(on_btn_back),        tw);
	g_signal_connect(tw->btn_fwd,    "clicked", G_CALLBACK(on_btn_fwd),         tw);
	g_signal_connect(tw->btn_reload, "clicked", G_CALLBACK(on_btn_reload),      tw);
	g_signal_connect(tw->urlbar,     "activate",G_CALLBACK(on_urlbar_activate), tw);
	g_signal_connect(tw->urlbar, "focus-in-event",
	                 G_CALLBACK(on_urlbar_focus_in),  tw);
	g_signal_connect(tw->urlbar, "focus-out-event",
	                 G_CALLBACK(on_urlbar_focus_out), tw);
	g_signal_connect(tw->btn_bmarks, "clicked", G_CALLBACK(on_btn_bmarks),      tw);
	g_signal_connect(tw->btn_private, "clicked", G_CALLBACK(on_btn_private),     NULL);

	gtk_widget_set_valign(tw->btn_back,     GTK_ALIGN_CENTER);
	gtk_widget_set_valign(tw->btn_fwd,      GTK_ALIGN_CENTER);
	gtk_widget_set_valign(tw->btn_reload,   GTK_ALIGN_CENTER);
	gtk_widget_set_valign(tw->btn_bmarks,   GTK_ALIGN_CENTER);
	gtk_widget_set_valign(tw->btn_private,  GTK_ALIGN_CENTER);
	gtk_widget_set_valign(tw->btn_menu,     GTK_ALIGN_CENTER);
	gtk_widget_set_valign(tw->urlbar,       GTK_ALIGN_CENTER);

	/* One centred group: nav buttons · URL bar · action buttons, all packed
	 * into a single box used as the header-bar custom title. The buttons hug
	 * the URL bar on each side instead of being pinned to the window edges.
	 * The URL bar (expand+fill) absorbs width changes up to its max_width;
	 * the buttons keep their natural size. */
	GtkWidget *title_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_box_pack_start(GTK_BOX(title_box), tw->btn_back,     FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(title_box), tw->btn_fwd,      FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(title_box), tw->btn_reload,   FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(title_box), tw->urlbar,       TRUE,  TRUE,  0);
	gtk_box_pack_start(GTK_BOX(title_box), tw->btn_bmarks,   FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(title_box), tw->btn_private,  FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(title_box), tw->btn_menu,     FALSE, FALSE, 0);

	gtk_widget_set_hexpand(tw->urlbar, FALSE);
	gtk_header_bar_set_custom_title(GTK_HEADER_BAR(bar), title_box);

	return bar;
}

void window_sync_tab(ToileWindow *tw)
{
	ToileView *wv = tabs_current_wv(tw);
	if (!wv)
		return;

	const char *uri = webview_get_uri(wv);
	if (uri) {
		if (strcmp(uri, "toile://home") == 0)
			gtk_entry_set_text(GTK_ENTRY(tw->urlbar), "");
		else
			gtk_entry_set_text(GTK_ENTRY(tw->urlbar), uri);
	}

	gtk_widget_set_sensitive(tw->btn_back,
	                         webview_can_go_back(wv));
	gtk_widget_set_sensitive(tw->btn_fwd,
	                         webview_can_go_forward(wv));

	const char *title = webview_get_title(wv);
	if (!title || *title == '\0')
		title = WIN_TITLE;
	char *wtitle = g_strdup_printf("%s - %s", title, WIN_TITLE);
	gtk_window_set_title(GTK_WINDOW(tw->window), wtitle);
	g_free(wtitle);
}

static int window_count = 0;

/* The size to open with next time: the restored one, not the
 * maximized, fullscreen or tiled size */
static gboolean on_window_configure(GtkWidget *win, GdkEventConfigure *e,
                                    gpointer data)
{
	(void)e;
	ToileWindow *tw = data;
	GdkWindow *gw = gtk_widget_get_window(win);
	if (gw && !(gdk_window_get_state(gw) & (GDK_WINDOW_STATE_MAXIMIZED |
	    GDK_WINDOW_STATE_FULLSCREEN | GDK_WINDOW_STATE_TILED)))
		gtk_window_get_size(GTK_WINDOW(win), &tw->prefs.win_width,
		                    &tw->prefs.win_height);
	return FALSE;
}

static gboolean on_window_state(GtkWidget *win, GdkEventWindowState *e,
                                gpointer data)
{
	(void)win;
	ToileWindow *tw = data;
	tw->prefs.win_maximized =
		(e->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) != 0;
	return FALSE;
}

/* Only the size goes to toilerc, over what is on disk now: another
 * window may have changed a setting since this one loaded them. */
static void save_window_size(ToileWindow *tw)
{
	ToilePrefs p;
	memset(&p, 0, sizeof(p));
	prefs_load(&p);
	p.win_width     = tw->prefs.win_width;
	p.win_height    = tw->prefs.win_height;
	p.win_maximized = tw->prefs.win_maximized;
	prefs_save(&p);
	prefs_free(&p);
}

static void on_window_destroy(GtkWidget *win, gpointer data)
{
	(void)data;
	window_count--;
	ToileWindow *tw = g_object_get_data(G_OBJECT(win), "toile-window");
	if (tw) {
		save_window_size(tw);
		prefs_free(&tw->prefs);
		g_free(tw);
	}
	if (window_count <= 0)
		gtk_main_quit();
}

/* Common GTK widget construction shared by normal and private windows.
 * Caller must have loaded tw->prefs before calling this. */
static void window_build(ToileWindow *tw)
{
	tw->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	add_class(tw->window, "toile-window");
	gtk_window_set_default_size(GTK_WINDOW(tw->window),
	                            tw->prefs.win_width  ? tw->prefs.win_width  : WIN_WIDTH,
	                            tw->prefs.win_height ? tw->prefs.win_height : WIN_HEIGHT);
	if (tw->prefs.win_maximized)
		gtk_window_maximize(GTK_WINDOW(tw->window));
	window_count++;
	g_object_set_data(G_OBJECT(tw->window), "toile-window", tw);
	g_signal_connect(tw->window, "destroy", G_CALLBACK(on_window_destroy), NULL);
	g_signal_connect(tw->window, "configure-event",
	                 G_CALLBACK(on_window_configure), tw);
	g_signal_connect(tw->window, "window-state-event",
	                 G_CALLBACK(on_window_state), tw);

	tw->vbox           = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *toolbar = build_toolbar(tw);
	tw->toolbar        = toolbar;

	setup_url_completion(tw);

	tw->notebook = gtk_notebook_new();
	gtk_notebook_set_scrollable(GTK_NOTEBOOK(tw->notebook), TRUE);

	GtkWidget *btn_new = window_icon_button("list-add-symbolic", "+");
	add_class(btn_new, "toile-newtab");
	gtk_button_set_relief(GTK_BUTTON(btn_new), GTK_RELIEF_NONE);
	gtk_widget_set_tooltip_text(btn_new, _("New tab (Ctrl+T)"));
	g_signal_connect(btn_new, "clicked", G_CALLBACK(on_btn_new_tab), tw);
	gtk_notebook_set_action_widget(GTK_NOTEBOOK(tw->notebook),
	                               btn_new, GTK_PACK_END);
	gtk_widget_show(btn_new);

	tw->downloads_bar = build_downloads_bar();

	gtk_window_set_titlebar(GTK_WINDOW(tw->window), toolbar);

	gtk_box_pack_start(GTK_BOX(tw->vbox), tw->notebook,      TRUE,  TRUE,  0);
	gtk_box_pack_end  (GTK_BOX(tw->vbox), tw->downloads_bar, FALSE, FALSE, 0);

	gtk_container_add(GTK_CONTAINER(tw->window), tw->vbox);

	shortcuts_connect(tw);
	downloads_init(tw);

	gtk_widget_show_all(tw->window);
	gtk_widget_hide(tw->downloads_bar);
}

ToileWindow *window_new(const char *uri)
{
	ToileWindow *tw = g_new0(ToileWindow, 1);
	prefs_load(&tw->prefs);
	webview_set_search_url(tw->prefs.search_url);
	webview_apply_cookie_policy(tw->prefs.cookie_policy);
	webview_apply_hw_accel(tw->prefs.hw_accel);
	scheme_init(webview_context(), tw);
	load_css();

	window_build(tw);
	gtk_window_set_title(GTK_WINDOW(tw->window), WIN_TITLE);

	tabs_new_tab(tw, uri);
	return tw;
}

ToileWindow *window_new_private(const char *uri)
{
	ToileWindow *tw = g_new0(ToileWindow, 1);
	prefs_load(&tw->prefs);
	webview_apply_hw_accel(tw->prefs.hw_accel);
	tw->is_private = TRUE;

	/* one shared ephemeral context for all tabs in this private window;
	 * Soie has no context, its tabs are private views (tabs_new_tab) */
#ifndef ENGINE_SOIE
	tw->private_ctx = webkit_web_context_new_ephemeral();
	webkit_web_context_set_cache_model(tw->private_ctx,
	                                   WEBKIT_CACHE_MODEL_WEB_BROWSER);
#endif
	scheme_init(tw->private_ctx, tw);

	load_css();
	window_build(tw);

	char *title = g_strdup_printf(_("Private - %s"), WIN_TITLE);
	gtk_window_set_title(GTK_WINDOW(tw->window), title);
	g_free(title);
	add_class(tw->window, "private");

	tabs_new_tab(tw, uri);
	return tw;
}

/* ── Screenshot ──────────────────────────────────────────────────── */

static gboolean popover_close(gpointer data)
{
	gtk_widget_destroy(data);
	g_object_unref(data);
	return G_SOURCE_REMOVE;
}

/* The URL bar is held (a ref) until the PNG is written: with WebKit the
 * window may be closed by then. */
static void on_screenshot(gboolean ok, const char *path, gpointer data)
{
	GtkWidget *urlbar = data;

	if (gtk_widget_get_mapped(urlbar)) {
		char *msg = g_strdup_printf(ok ? _("Screenshot saved: %s")
		                               : _("Screenshot failed: %s"), path);
		GtkWidget *pop = gtk_popover_new(urlbar);
		GtkWidget *label = gtk_label_new(msg);

		g_object_set(label, "margin", 8, NULL);
		gtk_container_add(GTK_CONTAINER(pop), label);
		gtk_popover_set_modal(GTK_POPOVER(pop), FALSE);
		gtk_widget_show(label);
		gtk_popover_popup(GTK_POPOVER(pop));
		g_timeout_add_seconds(3, popover_close, g_object_ref(pop));
		g_free(msg);
	}
	g_object_unref(urlbar);
}

void window_screenshot(ToileWindow *tw)
{
	ToileView *wv = tabs_current_wv(tw);
	const char *dir = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);

	if (!wv)
		return;
	if (!dir)
		dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
	if (!dir)
		dir = g_get_home_dir();
	g_mkdir_with_parents(dir, 0755);

	GDateTime *now = g_date_time_new_now_local();
	char *stamp = g_date_time_format(now, "%Y%m%d-%H%M%S");
	char *name = g_strdup_printf("toile-%s.png", stamp);
	char *path = g_build_filename(dir, name, NULL);

	/* Two in the same second: toile-<stamp>-2.png and so on */
	for (int n = 2; g_file_test(path, G_FILE_TEST_EXISTS); n++) {
		g_free(name);
		g_free(path);
		name = g_strdup_printf("toile-%s-%d.png", stamp, n);
		path = g_build_filename(dir, name, NULL);
	}
	webview_snapshot(wv, path, on_screenshot, g_object_ref(tw->urlbar));

	g_free(path);
	g_free(name);
	g_free(stamp);
	g_date_time_unref(now);
}
