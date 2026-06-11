/* webview.c — WebKitWebView wrapper, shared context/settings/cookies
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include "webview.h"
#include "config.h"
#include "adblock.h"

#ifndef PREFIX
#define PREFIX "/usr/local"
#endif

static WebKitWebContext         *wk_ctx          = NULL;
static WebKitSettings           *wk_settings     = NULL;
static WebKitUserContentManager *wk_ucm          = NULL;
static WebKitUserContentFilterStore *wk_filter_store = NULL;
static char                     *search_url      = NULL;

/* ── Data file resolution ─────────────────────────────────────────── */

static char *find_data_file(const char *filename)
{
	static char *data_dir = NULL;
	if (!data_dir) {
		char *exe = g_file_read_link("/proc/self/exe", NULL);
		if (exe) {
			char *dir  = g_path_get_dirname(exe);
			char *path = g_build_filename(dir, "data", filename, NULL);
			g_free(exe);
			g_free(dir);
			if (g_file_test(path, G_FILE_TEST_EXISTS)) {
				data_dir = g_path_get_dirname(path);
				g_free(path);
			} else {
				g_free(path);
			}
		}
		if (!data_dir)
			data_dir = g_build_filename(PREFIX, "share", "toile", NULL);
	}
	return g_build_filename(data_dir, filename, NULL);
}

char *webview_find_data_file(const char *filename)
{
	return find_data_file(filename);
}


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

/* ── Homepage (shared cache for load_html + scheme handler) ─────── */

static char *home_html_cache = NULL;

const char *webview_get_homepage_html(void)
{
	if (!home_html_cache) {
		char  *path = find_data_file("homepage.html");
		gsize  len  = 0;
		g_file_get_contents(path, &home_html_cache, &len, NULL);
		g_free(path);
		if (!home_html_cache)
			home_html_cache = g_strdup("");
	}
	return home_html_cache;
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

/* ── Smart URI / search ──────────────────────────────────────────── */

void webview_set_search_url(const char *url)
{
	g_free(search_url);
	search_url = g_strdup(url ? url : SEARCH_URL);
}

static gboolean looks_like_uri(const char *s)
{
	if (strchr(s, ' '))   return FALSE;
	if (strstr(s, "://")) return TRUE;
	if (strncmp(s, "about:",    6) == 0) return TRUE;
	if (strncmp(s, "localhost", 9) == 0) return TRUE;
	const char *dot = strchr(s, '.');
	return dot && dot != s && *(dot + 1) != '\0';
}

/* Strip the scheme prefix for a cleaner URL-bar display (https/http/file).
 * Also drops a lone trailing slash on a bare host ("example.com/" →
 * "example.com"). The result round-trips through webview_clean_uri().
 * Caller must g_free(). */
char *webview_display_uri(const char *uri)
{
	if (!uri) return g_strdup("");

	const char *p = uri;
	if      (strncmp(p, "https://", 8) == 0) p += 8;
	else if (strncmp(p, "http://",  7) == 0) p += 7;
	else if (strncmp(p, "file://",  7) == 0) p += 7;

	char  *s = g_strdup(p);
	gsize  n = strlen(s);
	/* lone trailing slash → bare host, drop it */
	if (n > 1 && s[n - 1] == '/' && strchr(s, '/') == s + n - 1)
		s[n - 1] = '\0';
	return s;
}

char *webview_clean_uri(const char *input)
{
	while (*input == ' ') input++;

	/* Absolute path → local file (round-trips a stripped file:// display) */
	if (input[0] == '/')
		return g_strdup_printf("file://%s", input);

	if (strncmp(input, "http://",  7) == 0 ||
	    strncmp(input, "https://", 8) == 0 ||
	    strncmp(input, "file://",  7) == 0 ||
	    strncmp(input, "toile://", 8) == 0 ||
	    strncmp(input, "about:",   6) == 0)
		return g_strdup(input);

	if (looks_like_uri(input))
		return g_strdup_printf("https://%s", input);

	const char *base = search_url ? search_url : SEARCH_URL;
	char *encoded = g_uri_escape_string(input, NULL, FALSE);
	char *uri = g_strdup_printf("%s%s", base, encoded);
	g_free(encoded);
	return uri;
}
