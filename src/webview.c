/* webview.c — WebKitWebView wrapper, signals, settings
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include "webview.h"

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
	if (strncmp(input, "http://", 7) == 0 ||
	    strncmp(input, "https://", 8) == 0 ||
	    strncmp(input, "file://", 7) == 0 ||
	    strncmp(input, "about:", 6) == 0)
		return g_strdup(input);

	return g_strdup_printf("https://%s", input);
}
