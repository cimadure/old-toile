/* webview.h — WebKitWebView wrapper
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef WEBVIEW_H
#define WEBVIEW_H

#include <gtk/gtk.h>
#include <webkit2/webkit2.h>

/* Creates a scrolled window containing a new WebKitWebView.
 * The WebKitWebView pointer is stored in *wv_out. */
GtkWidget *webview_new(WebKitWebView **wv_out);

/* Like webview_new but creates the view related to `sibling` so they share
 * the same WebContext, cookie store, and process — required by the WebKit
 * `create` signal when opening target=_blank links in a new tab. */
GtkWidget *webview_new_related(WebKitWebView *sibling, WebKitWebView **wv_out);

/* Register custom toile:// URI scheme (call once before window_new). */
void webview_register_schemes(void);

void webview_load_uri(WebKitWebView *wv, const char *uri);

/* Returns a URI to load: prepends https:// if no scheme present. */
char *webview_clean_uri(const char *input);

#endif /* WEBVIEW_H */
