/* webview.c — WebKitWebView wrapper, signals, settings
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include "webview.h"
#include "config.h"

#ifndef PREFIX
#define PREFIX "/usr/local"
#endif

/* Resolve a data filename: try next to the binary first (dev), then PREFIX. */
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

/* Load homepage.html via webkit_web_view_load_html() so no custom scheme
 * registration is needed. The base URI keeps the URL bar showing toile://home. */
static void load_home(WebKitWebView *wv)
{
	static char *home_html = NULL;
	if (!home_html) {
		char  *path = find_data_file("homepage.html");
		gsize  length = 0;
		g_file_get_contents(path, &home_html, &length, NULL);
		g_free(path);
	}
	if (home_html) {
		webkit_web_view_load_html(wv, home_html, "toile://home");
	} else {
		webkit_web_view_load_uri(wv, "https://www.slitaz.org");
	}
}

static void ensure_favicon_db(WebKitWebContext *ctx)
{
	static gboolean done = FALSE;
	if (done) return;
	done = TRUE;
	char *dir = g_build_filename(g_get_user_cache_dir(), "toile", "favicons", NULL);
	g_mkdir_with_parents(dir, 0700);
	webkit_web_context_set_favicon_database_directory(ctx, dir);
	g_free(dir);
}

static GtkWidget *wrap_in_scroll(WebKitWebView *wv, WebKitWebView **wv_out)
{
	WebKitWebContext *ctx = webkit_web_view_get_context(wv);
	ensure_favicon_db(ctx);

	WebKitSettings *settings = webkit_web_view_get_settings(wv);
	webkit_settings_set_enable_javascript(settings, TRUE);
	webkit_settings_set_enable_page_cache(settings, TRUE);
	webkit_settings_set_enable_media(settings, FALSE);
	webkit_settings_set_enable_webaudio(settings, FALSE);
	webkit_settings_set_enable_smooth_scrolling(settings, FALSE);
webkit_settings_set_user_agent_with_application_details(
		settings, "Toile", "1.0");
	webkit_web_context_set_cache_model(ctx, WEBKIT_CACHE_MODEL_WEB_BROWSER);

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
	WebKitWebView *wv = WEBKIT_WEB_VIEW(webkit_web_view_new());
	return wrap_in_scroll(wv, wv_out);
}

GtkWidget *webview_new_related(WebKitWebView *sibling, WebKitWebView **wv_out)
{
	WebKitWebView *wv = WEBKIT_WEB_VIEW(
		webkit_web_view_new_with_related_view(sibling));
	return wrap_in_scroll(wv, wv_out);
}

/* Intercept toile://home and serve it via load_html(); pass everything
 * else straight to WebKit. */
void webview_load_uri(WebKitWebView *wv, const char *uri)
{
	if (strcmp(uri, "toile://home") == 0)
		load_home(wv);
	else
		webkit_web_view_load_uri(wv, uri);
}

static char *search_url = NULL;

void webview_set_search_url(const char *url)
{
	g_free(search_url);
	search_url = g_strdup(url ? url : SEARCH_URL);
}

static gboolean looks_like_uri(const char *s)
{
	if (strchr(s, ' '))  return FALSE;   /* spaces → search */
	if (strstr(s, "://")) return TRUE;   /* explicit scheme */
	if (strncmp(s, "about:",    6) == 0) return TRUE;
	if (strncmp(s, "localhost", 9) == 0) return TRUE;
	/* hostname heuristic: has a dot with text on both sides */
	const char *dot = strchr(s, '.');
	return dot && dot != s && *(dot + 1) != '\0';
}

char *webview_clean_uri(const char *input)
{
	/* strip leading whitespace */
	while (*input == ' ') input++;

	if (strncmp(input, "http://",  7) == 0 ||
	    strncmp(input, "https://", 8) == 0 ||
	    strncmp(input, "file://",  7) == 0 ||
	    strncmp(input, "toile://", 8) == 0 ||
	    strncmp(input, "about:",   6) == 0)
		return g_strdup(input);

	if (looks_like_uri(input))
		return g_strdup_printf("https://%s", input);

	/* search query */
	const char *base = search_url ? search_url : SEARCH_URL;
	char *encoded = g_uri_escape_string(input, NULL, FALSE);
	char *uri = g_strdup_printf("%s%s", base, encoded);
	g_free(encoded);
	return uri;
}
