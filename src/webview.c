/* webview.c — WebKitWebView wrapper, signals, settings
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include <gio/gio.h>
#include "webview.h"

#ifndef PREFIX
#define PREFIX "/usr/local"
#endif

/* Resolve a data filename: try the directory next to the running binary
 * first (dev mode: toile lives at project root alongside data/), then the
 * installed prefix. Returns a newly-allocated absolute path. */
static char *find_data_file(const char *filename)
{
	/* Resolve the real path of the running executable via /proc/self/exe.
	 * g_file_read_link() is GLib's C99-safe wrapper for readlink(). */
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

	/* Fall back to the installed share directory */
	return g_build_filename(PREFIX, "share", "toile", filename, NULL);
}

/* toile:// URI scheme handler — serves local HTML files.
 * toile://home → homepage.html (dev: data/, installed: PREFIX/share/toile/). */
static void toile_scheme_cb(WebKitURISchemeRequest *req, gpointer data)
{
	(void)data;
	const char *uri  = webkit_uri_scheme_request_get_uri(req);
	const char *page = uri + strlen("toile://");

	char *filename = g_strdup_printf("%s.html", page);
	char *path     = find_data_file(filename);
	g_free(filename);

	char   *content = NULL;
	gsize   length  = 0;
	GError *err     = NULL;

	g_file_get_contents(path, &content, &length, &err);
	g_free(path);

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
