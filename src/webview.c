/* webview.c — WebKitWebView wrapper, signals, settings
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include "webview.h"

#ifndef PREFIX
#define PREFIX "/usr/local"
#endif

/* Resolve a data filename: try next to the binary first (dev), then PREFIX. */
static char *find_data_file(const char *filename)
{
	char *exe = g_file_read_link("/proc/self/exe", NULL);
	if (exe) {
		char *dir  = g_path_get_dirname(exe);
		char *path = g_build_filename(dir, "data", filename, NULL);
		g_free(exe);
		g_free(dir);
		if (g_file_test(path, G_FILE_TEST_EXISTS))
			return path;
		g_free(path);
	}
	return g_build_filename(PREFIX, "share", "toile", filename, NULL);
}

/* Load homepage.html via webkit_web_view_load_html() so no custom scheme
 * registration is needed. The base URI keeps the URL bar showing toile://home. */
static void load_home(WebKitWebView *wv)
{
	char  *path    = find_data_file("homepage.html");
	char  *content = NULL;
	gsize  length  = 0;

	if (g_file_get_contents(path, &content, &length, NULL)) {
		webkit_web_view_load_html(wv, content, "toile://home");
		g_free(content);
	} else {
		/* Fallback: load slitaz.org if the file is missing */
		webkit_web_view_load_uri(wv, "https://www.slitaz.org");
	}
	g_free(path);
}

static GtkWidget *wrap_in_scroll(WebKitWebView *wv, WebKitWebView **wv_out)
{
	WebKitSettings *settings = webkit_web_view_get_settings(wv);
	webkit_settings_set_enable_javascript(settings, TRUE);
	webkit_settings_set_enable_page_cache(settings, TRUE);
	webkit_settings_set_user_agent_with_application_details(
		settings, "Toile", "1.0");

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

char *webview_clean_uri(const char *input)
{
	if (strncmp(input, "http://",  7) == 0 ||
	    strncmp(input, "https://", 8) == 0 ||
	    strncmp(input, "file://",  7) == 0 ||
	    strncmp(input, "toile://", 8) == 0 ||
	    strncmp(input, "about:",   6) == 0)
		return g_strdup(input);

	return g_strdup_printf("https://%s", input);
}
