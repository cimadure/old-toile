/* webview.h — web engine layer: WebKitGTK (webview.c) or Soie (webview-soie.c),
 * shared helpers in uri.c
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef WEBVIEW_H
#define WEBVIEW_H

#include <gtk/gtk.h>

/* ToileView is the engine's view widget, ToileContext what a private
 * window keeps (WebKit only). Build with ENGINE=soie in config.mk for
 * Soie; WebKitGTK 4.1 is the default. */
#ifdef ENGINE_SOIE
#include <soie-view.h>
typedef SoieView ToileView;
typedef void     ToileContext;
#else
#include <webkit2/webkit2.h>
typedef WebKitWebView    ToileView;
typedef WebKitWebContext ToileContext;
#endif

/* One-time init: shared WebKitWebContext, cookie jar, settings.
 * Must be called from main() before window_new(). */
void webview_init(void);

/* Apply cookie acceptance policy to the shared cookie manager.
 * policy: "all" | "same-origin" | "none". Call after prefs are loaded. */
void webview_apply_cookie_policy(const char *policy);

/* Set the GPU compositing policy on the shared settings, before the first
 * view is created. policy: "on-demand" (default) | "never" | "always".
 * "never" avoids software-GL stalls on GPU-less hardware (SliTaz target). */
void webview_apply_hw_accel(const char *policy);

/* Returns the shared WebKitWebContext (valid after webview_init). */
ToileContext *webview_context(void);

#ifndef ENGINE_SOIE
/* Recompile the adblock content filter from the current blocklist and apply
 * it to every webview's shared content manager. Called at startup and after
 * the blocklist changes (toile://blocklist add/remove). Async, non-blocking. */
void webview_refresh_adblock(void);
#endif

/* Creates a scrolled window containing a new WebKitWebView (shared context). */
GtkWidget *webview_new(ToileView **wv_out);

#ifdef ENGINE_SOIE
/* Creates a view with in-memory cookies (used for private windows). */
GtkWidget *webview_new_private(ToileView **wv_out);
#else
/* Creates a webview using an explicit context (used for private windows). */
GtkWidget *webview_new_with_ctx(WebKitWebContext *ctx, WebKitWebView **wv_out);

/* Like webview_new but creates the view related to `sibling` so they share
 * the same WebContext, cookie store, and process — required by the WebKit
 * `create` signal when opening target=_blank links in a new tab. */
GtkWidget *webview_new_related(WebKitWebView *sibling, WebKitWebView **wv_out);
#endif

void webview_load_uri(ToileView *wv, const char *uri);

/* Engine-neutral accessors, the WebKitWebView calls of the same name. */
const char *webview_get_uri(ToileView *wv);
const char *webview_get_title(ToileView *wv);
gboolean    webview_can_go_back(ToileView *wv);
gboolean    webview_can_go_forward(ToileView *wv);
void        webview_go_back(ToileView *wv);
void        webview_go_forward(ToileView *wv);
void        webview_reload(ToileView *wv);
double      webview_get_zoom(ToileView *wv);
void        webview_set_zoom(ToileView *wv, double zoom);

/* Save the visible part of the page to a PNG file at path, then call
 * done(ok, path, data): at once with Soie, later with WebKit. */
typedef void (*ToileSnapshotFunc)(gboolean ok, const char *path,
                                  gpointer data);
void webview_snapshot(ToileView *wv, const char *path,
                      ToileSnapshotFunc done, gpointer data);

/* Find in page: dir 0 searches text (NULL or "" ends the search), 1 and
 * -1 go to the next and previous match. The match count is written to
 * the label given to webview_find_set_label(). */
void webview_find(ToileView *wv, const char *text, int dir);
void webview_find_set_label(ToileView *wv, GtkWidget *label);

/* Set the search engine base URL (query is appended URL-encoded).
 * Called once at startup from window_new after prefs are loaded. */
void webview_set_search_url(const char *url);

/* Returns a URI to load: detects URLs vs search queries and routes
 * accordingly; bare words/sentences go to the configured search engine. */
char *webview_clean_uri(const char *input);

/* Returns a cleaned-up form of `uri` for display in the URL bar: strips the
 * https://, http:// and file:// scheme prefixes and a lone trailing slash.
 * Round-trips through webview_clean_uri(). Caller must g_free(). */
char *webview_display_uri(const char *uri);

/* Resolves a data filename (next to binary in dev, PREFIX/share/toile installed).
 * Returned string must be g_free()'d by the caller. */
char *webview_find_data_file(const char *filename);

/* Returns cached homepage HTML (loaded once from disk, never freed). */
const char *webview_get_homepage_html(void);

#endif /* WEBVIEW_H */
