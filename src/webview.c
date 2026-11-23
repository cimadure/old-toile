/* webview.c — WebKitGTK engine: shared context/settings/cookies, views
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include <glib/gi18n.h>
#include "webview.h"
#include "config.h"
#include "adblock.h"

static WebKitWebContext         *wk_ctx          = NULL;
static WebKitSettings           *wk_settings     = NULL;
static WebKitUserContentManager *wk_ucm          = NULL;
static WebKitUserContentFilterStore *wk_filter_store = NULL;

/* ── One-time initialisation (P1 + P2 + P3 + P5) ─────────────────── */

void webview_init(void)
{
	char *data_dir  = g_build_filename(g_get_user_data_dir(),  "toile", NULL);
	char *cache_dir = g_build_filename(g_get_user_cache_dir(), "toile", NULL);
	g_mkdir_with_parents(data_dir,  0700);
	g_mkdir_with_parents(cache_dir, 0700);

	/* P1 — explicit data manager → one shared disk cache across all tabs */
	WebKitWebsiteDataManager *dm = webkit_website_data_manager_new(
		"base-data-directory",  data_dir,
		"base-cache-directory", cache_dir,
		NULL);

	/* P2 — persistent cookie jar; no third-party cookies */
	char *cookie_path = g_build_filename(data_dir, "cookies.sqlite", NULL);
	WebKitCookieManager *cm = webkit_website_data_manager_get_cookie_manager(dm);
	webkit_cookie_manager_set_persistent_storage(cm, cookie_path,
		WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
	webkit_cookie_manager_set_accept_policy(cm,
		WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY);
	g_free(cookie_path);

	wk_ctx = webkit_web_context_new_with_website_data_manager(dm);
	g_object_unref(dm);

	webkit_web_context_set_cache_model(wk_ctx, WEBKIT_CACHE_MODEL_WEB_BROWSER);

	/* Shared content manager + compiled blocklist filter. Unlike the
	 * navigation-policy check (which only sees frame navigations), the
	 * content filter blocks ALL resource loads — scripts, images, XHR —
	 * from blocked domains. Compiled rules are cached on disk here. */
	wk_ucm = webkit_user_content_manager_new();
	char *filter_dir = g_build_filename(cache_dir, "filters", NULL);
	g_mkdir_with_parents(filter_dir, 0700);
	wk_filter_store = webkit_user_content_filter_store_new(filter_dir);
	g_free(filter_dir);
	webview_refresh_adblock();

	g_free(data_dir);
	g_free(cache_dir);

	/* P5 — single shared settings object, applied once to every view;
	 * P3 — DNS prefetching enabled here for free                       */
	wk_settings = webkit_settings_new();
	webkit_settings_set_enable_javascript(wk_settings, TRUE);
	webkit_settings_set_enable_page_cache(wk_settings, TRUE);
	webkit_settings_set_enable_media(wk_settings, FALSE);
	webkit_settings_set_enable_webaudio(wk_settings, FALSE);
	webkit_settings_set_enable_smooth_scrolling(wk_settings, FALSE);
	webkit_settings_set_user_agent_with_application_details(
		wk_settings, "Toile", "1.0");
}

WebKitWebContext *webview_context(void)
{
	return wk_ctx;
}

/* ── Adblock content filter ──────────────────────────────────────── */

static void on_filter_saved(GObject *src, GAsyncResult *res, gpointer data)
{
	(void)data;
	GError *err = NULL;
	WebKitUserContentFilter *filter =
		webkit_user_content_filter_store_save_finish(
			WEBKIT_USER_CONTENT_FILTER_STORE(src), res, &err);
	if (filter) {
		webkit_user_content_manager_remove_all_filters(wk_ucm);
		webkit_user_content_manager_add_filter(wk_ucm, filter);
		webkit_user_content_filter_unref(filter);
	} else {
		g_warning("adblock: content filter compile failed: %s",
		          err ? err->message : "unknown");
		if (err)
			g_error_free(err);
	}
}

void webview_refresh_adblock(void)
{
	if (!wk_ucm || !wk_filter_store)
		return;
	char *json = adblock_build_json_rules();
	if (!json) {
		/* Empty blocklist → drop any active filter */
		webkit_user_content_manager_remove_all_filters(wk_ucm);
		return;
	}
	GBytes *src = g_bytes_new_take(json, strlen(json));
	webkit_user_content_filter_store_save(wk_filter_store, "toile-blocklist",
		src, NULL, on_filter_saved, NULL);
	g_bytes_unref(src);
}

/* ── Webview factory ─────────────────────────────────────────────── */

static GtkWidget *wrap_in_scroll(WebKitWebView *wv, WebKitWebView **wv_out)
{
	webkit_web_view_set_settings(wv, wk_settings);

	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
	                               GTK_POLICY_AUTOMATIC,
	                               GTK_POLICY_AUTOMATIC);
	gtk_container_add(GTK_CONTAINER(scroll), GTK_WIDGET(wv));

	if (wv_out)
		*wv_out = wv;

	return scroll;
}

GtkWidget *webview_new(WebKitWebView **wv_out)
{
	WebKitWebView *wv = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
		"web-context",           wk_ctx,
		"user-content-manager",  wk_ucm,
		NULL));
	return wrap_in_scroll(wv, wv_out);
}

GtkWidget *webview_new_with_ctx(WebKitWebContext *ctx, WebKitWebView **wv_out)
{
	WebKitWebView *wv = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
		"web-context",           ctx,
		"user-content-manager",  wk_ucm,
		NULL));
	return wrap_in_scroll(wv, wv_out);
}

GtkWidget *webview_new_related(WebKitWebView *sibling, WebKitWebView **wv_out)
{
	/* related-view inherits the context from sibling; we additionally pin
	 * the shared content manager so window.open() popups are filtered too. */
	WebKitWebView *wv = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
		"related-view",          sibling,
		"user-content-manager",  wk_ucm,
		NULL));
	return wrap_in_scroll(wv, wv_out);
}

/* ── Cookie policy ───────────────────────────────────────────────── */

void webview_apply_cookie_policy(const char *policy)
{
	WebKitWebsiteDataManager *dm =
		webkit_web_context_get_website_data_manager(wk_ctx);
	WebKitCookieManager *cm =
		webkit_website_data_manager_get_cookie_manager(dm);
	WebKitCookieAcceptPolicy p = WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY;
	if (policy) {
		if (strcmp(policy, "all")  == 0)
			p = WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS;
		else if (strcmp(policy, "none") == 0)
			p = WEBKIT_COOKIE_POLICY_ACCEPT_NEVER;
	}
	webkit_cookie_manager_set_accept_policy(cm, p);
}

/* ── Hardware acceleration policy ─────────────────────────────────── */

void webview_apply_hw_accel(const char *policy)
{
	if (!wk_settings || !policy)
		return;
	WebKitHardwareAccelerationPolicy p =
		WEBKIT_HARDWARE_ACCELERATION_POLICY_ON_DEMAND;
	if (strcmp(policy, "never") == 0)
		p = WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER;
	else if (strcmp(policy, "always") == 0)
		p = WEBKIT_HARDWARE_ACCELERATION_POLICY_ALWAYS;
	webkit_settings_set_hardware_acceleration_policy(wk_settings, p);
}

static void load_home(WebKitWebView *wv)
{
	const char *html = webview_get_homepage_html();
	if (html && *html)
		webkit_web_view_load_html(wv, html, "toile://home");
	else
		webkit_web_view_load_uri(wv, "https://www.slitaz.org");
}

/* ── URI loading ─────────────────────────────────────────────────── */

void webview_load_uri(WebKitWebView *wv, const char *uri)
{
	if (!wv || !uri) return;
	/* Serve toile://home via load_html — reliable even before WebKit
	 * processes the custom scheme registration on the first view.
	 * All other toile:// pages go through the registered scheme handler. */
	if (strcmp(uri, "toile://home") == 0)
		load_home(wv);
	else
		webkit_web_view_load_uri(wv, uri);
}


/* ── Engine-neutral accessors ────────────────────────────────────── */

const char *webview_get_uri(WebKitWebView *wv)
{
	return webkit_web_view_get_uri(wv);
}

const char *webview_get_title(WebKitWebView *wv)
{
	return webkit_web_view_get_title(wv);
}

gboolean webview_can_go_back(WebKitWebView *wv)
{
	return webkit_web_view_can_go_back(wv);
}

gboolean webview_can_go_forward(WebKitWebView *wv)
{
	return webkit_web_view_can_go_forward(wv);
}

void webview_go_back(WebKitWebView *wv)
{
	webkit_web_view_go_back(wv);
}

void webview_go_forward(WebKitWebView *wv)
{
	webkit_web_view_go_forward(wv);
}

void webview_reload(WebKitWebView *wv)
{
	webkit_web_view_reload(wv);
}

double webview_get_zoom(WebKitWebView *wv)
{
	return webkit_web_view_get_zoom_level(wv);
}

typedef struct {
	char              *path;
	ToileSnapshotFunc  done;
	gpointer           data;
} Snapshot;

static void on_snapshot(GObject *src, GAsyncResult *res, gpointer user)
{
	Snapshot *sn = user;
	cairo_surface_t *s = webkit_web_view_get_snapshot_finish(
		WEBKIT_WEB_VIEW(src), res, NULL);
	gboolean ok = s &&
		cairo_surface_write_to_png(s, sn->path) == CAIRO_STATUS_SUCCESS;

	if (s)
		cairo_surface_destroy(s);
	sn->done(ok, sn->path, sn->data);
	g_free(sn->path);
	g_free(sn);
}

void webview_snapshot(WebKitWebView *wv, const char *path,
                      ToileSnapshotFunc done, gpointer data)
{
	Snapshot *sn = g_new(Snapshot, 1);

	sn->path = g_strdup(path);
	sn->done = done;
	sn->data = data;
	webkit_web_view_get_snapshot(wv, WEBKIT_SNAPSHOT_REGION_VISIBLE,
		WEBKIT_SNAPSHOT_OPTIONS_NONE, NULL, on_snapshot, sn);
}

void webview_set_zoom(WebKitWebView *wv, double zoom)
{
	webkit_web_view_set_zoom_level(wv, zoom);
}

/* ── Find in page ────────────────────────────────────────────────── */

void webview_find(WebKitWebView *wv, const char *text, int dir)
{
	WebKitFindController *ctrl = webkit_web_view_get_find_controller(wv);
	if (dir > 0)
		webkit_find_controller_search_next(ctrl);
	else if (dir < 0)
		webkit_find_controller_search_previous(ctrl);
	else if (text && *text)
		webkit_find_controller_search(ctrl, text,
		    WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE |
		    WEBKIT_FIND_OPTIONS_WRAP_AROUND, 100);
	else
		webkit_find_controller_search_finish(ctrl);
}

static void on_found_text(WebKitFindController *ctrl, guint match_count,
                          gpointer data)
{
	(void)ctrl;
	GtkWidget *lbl = data;
	char *s = g_strdup_printf(ngettext("%u match", "%u matches",
	                                   match_count), match_count);
	gtk_label_set_text(GTK_LABEL(lbl), s);
	g_free(s);
}

static void on_failed_to_find(WebKitFindController *ctrl, gpointer data)
{
	(void)ctrl;
	GtkWidget *lbl = data;
	gtk_label_set_text(GTK_LABEL(lbl), _("No matches"));
}

void webview_find_set_label(WebKitWebView *wv, GtkWidget *label)
{
	WebKitFindController *ctrl = webkit_web_view_get_find_controller(wv);
	g_signal_connect(ctrl, "found-text",
	                 G_CALLBACK(on_found_text), label);
	g_signal_connect(ctrl, "failed-to-find-text",
	                 G_CALLBACK(on_failed_to_find), label);
}
