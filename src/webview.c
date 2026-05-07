/* webview.c — WebKitWebView wrapper, signals, settings
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include <gio/gio.h>
#include "webview.h"

#ifndef PREFIX
#define PREFIX "/usr/local"
#endif

/* toile:// URI scheme handler — serves local HTML files from data/ or
 * the installed share directory. toile://home → homepage.html. */
static void toile_scheme_cb(WebKitURISchemeRequest *req, gpointer data)
{
	(void)data;
	const char *uri  = webkit_uri_scheme_request_get_uri(req);
	const char *page = uri + strlen("toile://"); /* e.g. "home" */

	char *filename = g_strdup_printf("%s.html", page);

	/* Try development path first, then installed path */
	char *content = NULL;
	gsize length  = 0;
	GError *err   = NULL;

	char *dev_path = g_build_filename("data", filename, NULL);
	if (!g_file_get_contents(dev_path, &content, &length, NULL)) {
		char *inst_path = g_build_filename(PREFIX, "share", "toile",
		                                   filename, NULL);
		g_file_get_contents(inst_path, &content, &length, &err);
		g_free(inst_path);
	}
	g_free(dev_path);
	g_free(filename);

	if (content) {
		GInputStream *stream = g_memory_input_stream_new_from_data(
			content, (gssize)length, g_free);
		webkit_uri_scheme_request_finish(req, stream, (gint64)length,
		                                 "text/html; charset=utf-8");
		g_object_unref(stream);
	} else {
		if (!err)
			err = g_error_new(G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
			                  "toile: page '%s' not found", page);
		webkit_uri_scheme_request_finish_error(req, err);
		g_error_free(err);
	}
}

void webview_register_schemes(void)
{
	WebKitWebContext *ctx = webkit_web_context_get_default();
	webkit_web_context_register_uri_scheme(ctx, "toile",
	                                       toile_scheme_cb, NULL, NULL);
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

void webview_load_uri(WebKitWebView *wv, const char *uri)
{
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
