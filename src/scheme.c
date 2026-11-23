/* scheme.c — toile:// internal URI scheme handler
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include <glib/gi18n.h>
#include <gio/gio.h>
#include "scheme.h"
#include "bookmarks.h"
#include "history.h"
#ifndef ENGINE_SOIE
#include "adblock.h"
#endif
#include "downloads.h"
#include "prefs.h"
#include "webview.h"
#include "window.h"

/* ── Shared CSS injected into every toile:// page ────────────────── */

static const char *PAGE_CSS =
	"<style>"
	":root{--base:#0a0a0a;--surface:#161616;--raised:#1e1e1e;"
	"--border:#2a2a2a;--text:#e8e8e8;--muted:#999;--accent:#d45500;"
	"--tc:#a85030}"
	"*{box-sizing:border-box;margin:0;padding:0}"
	"body{background:var(--base);color:var(--text);"
	"font-family:'DejaVu Sans',sans-serif;font-size:16px;"
	"line-height:1.65;min-height:100vh}"
	"a{color:var(--accent);text-decoration:none}"
	"a:hover{text-decoration:underline}"
	"h1{font-size:1.8em;font-weight:300;letter-spacing:.1em;"
	"color:var(--accent);text-transform:uppercase;margin-bottom:8px}"
	"h2{font-size:.78em;font-weight:600;letter-spacing:.12em;"
	"text-transform:uppercase;color:var(--accent);"
	"border-bottom:1px solid var(--border);padding-bottom:6px;margin:28px 0 14px}"
	"nav{background:var(--surface);border-bottom:1px solid var(--border);"
	"padding:10px 24px;display:flex;gap:20px;align-items:center}"
	"nav .brand{font-size:.9em;font-weight:600;color:var(--accent);"
	"letter-spacing:.1em;text-transform:uppercase}"
	"nav a{font-size:.85em;color:var(--muted)}"
	"nav a:hover{color:var(--text)}"
	"main{max-width:900px;margin:0 auto;padding:36px 24px 64px}"
	"section{margin-bottom:36px}"
	"table{width:100%;border-collapse:collapse;font-size:.88em}"
	"th{text-align:left;color:var(--muted);font-weight:600;"
	"font-size:.78em;text-transform:uppercase;letter-spacing:.08em;"
	"padding:6px 0;border-bottom:1px solid var(--border)}"
	"td{padding:6px 0;border-bottom:1px solid #111;vertical-align:top}"
	"td:first-child{color:var(--muted);width:200px}"
	".pill{display:inline-block;padding:1px 8px;border-radius:10px;"
	"font-size:.78em;border:1px solid var(--border);color:var(--muted)}"
	"label{display:block;margin:10px 0 4px;font-size:.88em;color:var(--muted)}"
	"input[type=text],input[type=url],select{"
	"background:var(--raised);color:var(--text);"
	"border:1px solid var(--border);border-radius:6px;"
	"padding:6px 10px;font-size:15px;width:100%;"
	"appearance:none;-webkit-appearance:none;"
	"background-image:url(\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='10' height='6'%3E%3Cpath d='M0 0l5 6 5-6z' fill='%23666'/%3E%3C/svg%3E\");"
	"background-repeat:no-repeat;background-position:right 10px center;"
	"background-size:10px 6px;padding-right:28px}"
	"input[type=text],input[type=url]{"
	"background-image:none;padding-right:10px}"
	"input[type=text]:focus,input[type=url]:focus,select:focus{"
	"outline:none;border-color:var(--accent)}"
	"select option{background:var(--raised);color:var(--text)}"
	"input[type=radio]{accent-color:var(--accent)}"
	".row{display:flex;gap:12px;align-items:flex-end;margin-bottom:16px}"
	".row label{margin:0}"
	"fieldset{border:1px solid var(--border);border-radius:6px;"
	"padding:12px 16px;margin-bottom:16px}"
	"legend{color:var(--tc);font-size:.78em;text-transform:uppercase;"
	"letter-spacing:.08em;padding:0 6px}"
	"button,input[type=submit]{"
	"background:var(--raised);color:var(--accent);"
	"border:1px solid var(--border);border-radius:6px;"
	"padding:6px 16px;font-size:15px;cursor:pointer}"
	"button:hover,input[type=submit]:hover{"
	"background:#2a1a08;border-color:var(--accent)}"
	".banner{background:#1a2a0a;border:1px solid #2a4a1a;"
	"border-left:3px solid #4aaa2a;border-radius:6px;"
	"padding:10px 14px;font-size:.88em;color:#8acc6a;margin-bottom:20px}"
	".err{background:#2a0a0a;border:1px solid #4a1a1a;"
	"border-left:3px solid var(--accent);border-radius:6px;"
	"padding:10px 14px;font-size:.88em;color:#cc6a6a;margin-bottom:20px}"
	"</style>";

static const char *PAGE_CSP =
	"<meta http-equiv='Content-Security-Policy' "
	"content=\"default-src 'none'; "
	"style-src 'unsafe-inline'; "
	"img-src data:; "
	"script-src 'none'; "
	"frame-src 'none'; "
	"object-src 'none';\">";

static const char *PAGE_NAV =
	"<nav>"
	"<span class='brand'>Toile</span>"
	"<a href='toile://home'>Home</a>"
	"<a href='toile://about'>About</a>"
	"<a href='toile://admin'>Settings</a>"
	"<a href='toile://bookmarks'>Bookmarks</a>"
	"<a href='toile://history'>History</a>"
	"<a href='toile://downloads'>Downloads</a>"
#ifndef ENGINE_SOIE
	"<a href='toile://blocklist'>Blocklist</a>"
#endif
	"</nav>";

/* ── Page helpers ─────────────────────────────────────────────────── */

#ifdef ENGINE_SOIE
#define ENGINE_NAME "Soie"
/* Soie does not render every site yet: said on the home and about pages */
static const char *const engine_notice = N_(
	"This build of Toile runs on Soie, a young and lightweight web "
	"engine made for SliTaz. Not every site works yet: some pages may "
	"look wrong or lack features. We know about it, and each Soie "
	"release closes the gap. Learn more at "
	"<a href='https://soie.slitaz.org' style='color:var(--accent)'>"
	"soie.slitaz.org</a>.");
#else
#define ENGINE_NAME "WebKitGTK 4.1"

static void finish_html(WebKitURISchemeRequest *req, char *html)
{
	gsize len = strlen(html);
	GInputStream *stream = g_memory_input_stream_new_from_data(
		g_strdup(html), len, g_free);
	webkit_uri_scheme_request_finish(req, stream, len, "text/html; charset=utf-8");
	g_object_unref(stream);
}

static void finish_error(WebKitURISchemeRequest *req, const char *msg)
{
	GError *err = g_error_new(G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "%s", msg);
	webkit_uri_scheme_request_finish_error(req, err);
	g_error_free(err);
}
#endif

/* Quick HTML-attribute escaper. Reuses g_markup_escape_text which is
 * enough for attribute values inside single quotes. */
static char *escape_attr(const char *s)
{
	return g_markup_escape_text(s ? s : "", -1);
}

/* ── toile://home ─────────────────────────────────────────────────── */

#ifdef ENGINE_SOIE
/* The home page without its WebKit-only parts (<!-- webkit --> to
 * <!-- /webkit -->), the Soie notice at <!-- engine-notice --> */
static char *home_soie(const char *html)
{
	static const char open[] = "<!-- webkit -->", close[] = "<!-- /webkit -->";
	GString *s = g_string_new(NULL);
	const char *p = html, *a, *b;

	while ((a = strstr(p, open)) && (b = strstr(a, close))) {
		g_string_append_len(s, p, a - p);
		p = b + sizeof(close) - 1;
	}
	g_string_append(s, p);

	char *mark = strstr(s->str, "<!-- engine-notice -->");
	if (mark) {
		char *notice = g_strdup_printf("<section><div class='config-box'>"
			"<p><strong>%s</strong> - %s</p></div></section>",
			_("Soie engine"), _(engine_notice));
		g_string_insert(s, mark - s->str, notice);
		g_free(notice);
	}
	return g_string_free(s, FALSE);
}
#endif

static char *page_home(void)
{
	const char *cached = webview_get_homepage_html();
	if (cached && *cached)
#ifdef ENGINE_SOIE
		return home_soie(cached);
#else
		return g_strdup(cached);
#endif
	return g_strdup("<h1>Toile</h1><p>Homepage not found.</p>");
}

/* ── toile://about ────────────────────────────────────────────────── */

static char *page_about(void)
{
	return g_strdup_printf(
		"<!DOCTYPE html><html><head><meta charset='UTF-8'>%s"
		"<title>About - Toile</title>%s</head><body>%s<main>"
		"<h1>Toile</h1>"
		"<p style='color:var(--muted);margin-bottom:28px'>"
		"Lightweight web browser for SliTaz GNU/Linux</p>"
		"<section>"
		"<h2>Build info</h2>"
		"<table>"
		"<tr><td>Version</td><td>" VERSION "</td></tr>"
		"<tr><td>Engine</td><td>" ENGINE_NAME "</td></tr>"
		"<tr><td>Toolkit</td><td>GTK 3.24</td></tr>"
		"<tr><td>License</td><td>GPL-3.0-or-later</td></tr>"
		"<tr><td>Source</td><td><a href='https://hg.slitaz.org/toile'>"
		"hg.slitaz.org/toile</a></td></tr>"
		"</table>"
		"</section>"
#ifdef ENGINE_SOIE
		"<section>"
		"<h2>Limitations</h2>"
		"<p>%s</p>"
		"</section>"
#endif
		"<section>"
		"<h2>Internal pages</h2>"
		"<table>"
		"<tr><td><a href='toile://home'>toile://home</a></td>"
		"<td>New tab / start page</td></tr>"
		"<tr><td><a href='toile://about'>toile://about</a></td>"
		"<td>This page</td></tr>"
		"<tr><td><a href='toile://admin'>toile://admin</a></td>"
		"<td>Configuration</td></tr>"
		"<tr><td><a href='toile://bookmarks'>toile://bookmarks</a></td>"
		"<td>Bookmarks list</td></tr>"
		"<tr><td><a href='toile://history'>toile://history</a></td>"
		"<td>Browsing history</td></tr>"
		"<tr><td><a href='toile://downloads'>toile://downloads</a></td>"
		"<td>Active downloads</td></tr>"
#ifndef ENGINE_SOIE
		"<tr><td><a href='toile://blocklist'>toile://blocklist</a></td>"
		"<td>Adblock domain list</td></tr>"
#endif
		"</table>"
		"</section>"
		"</main></body></html>",
		PAGE_CSP, PAGE_CSS, PAGE_NAV
#ifdef ENGINE_SOIE
		, engine_notice
#endif
		);
}

/* ── toile://admin ────────────────────────────────────────────────── */

/* Parse a query string into a GHashTable<char*,char*> */
static GHashTable *parse_query(const char *query)
{
	GHashTable *t = g_hash_table_new_full(g_str_hash, g_str_equal,
	                                       g_free, g_free);
	if (!query || !*query)
		return t;
	char **pairs = g_strsplit(query, "&", -1);
	for (int i = 0; pairs[i]; i++) {
		char *eq = strchr(pairs[i], '=');
		if (!eq)
			continue;
		*eq = '\0';
		char *k = g_uri_unescape_string(pairs[i], NULL);
		char *v = g_uri_unescape_string(eq + 1, NULL);
		if (k && v)
			g_hash_table_insert(t, k, v);
		else {
			g_free(k);
			g_free(v);
		}
	}
	g_strfreev(pairs);
	return t;
}

static gboolean is_safe_url(const char *url)
{
	if (!url || *url == '\0')
		return FALSE;
	if (g_str_has_prefix(url, "http://")  ||
	    g_str_has_prefix(url, "https://") ||
	    g_str_has_prefix(url, "toile://") ||
	    g_str_has_prefix(url, "about:"))
		return TRUE;
	return FALSE;
}

static gboolean admin_apply(GHashTable *params, ToileWindow *tw)
{
	ToilePrefs *prefs = &tw->prefs;
	gboolean changed = FALSE;
	const char *v;

	v = g_hash_table_lookup(params, "theme");
	if (v && (strcmp(v, "dark") == 0 || strcmp(v, "light") == 0)) {
		gboolean want_light = strcmp(v, "light") == 0;
		g_free(prefs->theme);
		prefs->theme = g_strdup(v);
		/* Apply CSS class live if theme actually changed */
		if (want_light != tw->light_mode) {
			tw->light_mode = want_light;
			GtkStyleContext *ctx =
				gtk_widget_get_style_context(tw->window);
			if (want_light)
				gtk_style_context_add_class(ctx, "light");
			else
				gtk_style_context_remove_class(ctx, "light");
		}
		changed = TRUE;
	}
	v = g_hash_table_lookup(params, "home_url");
	if (v && *v && is_safe_url(v)) {
		g_free(prefs->home_url);
		prefs->home_url = g_strdup(v);
		changed = TRUE;
	}
	v = g_hash_table_lookup(params, "search_url");
	if (v && *v && is_safe_url(v)) {
		g_free(prefs->search_url);
		prefs->search_url = g_strdup(v);
		webview_set_search_url(prefs->search_url);
		changed = TRUE;
	}
	v = g_hash_table_lookup(params, "cookie_policy");
	if (v && *v) {
		g_free(prefs->cookie_policy);
		prefs->cookie_policy = g_strdup(v);
		webview_apply_cookie_policy(prefs->cookie_policy);
		changed = TRUE;
	}

	v = g_hash_table_lookup(params, "action");
	const char *confirm = g_hash_table_lookup(params, "confirm");
	if (v && strcmp(v, "clear_cookies") == 0 &&
	    confirm && strcmp(confirm, "1") == 0) {
#ifdef ENGINE_SOIE
		soie_view_clear_cookies(tw->is_private);
#else
		WebKitWebsiteDataManager *dm =
			webkit_web_context_get_website_data_manager(
				tw->is_private
					? tw->private_ctx
					: webview_context());
		webkit_website_data_manager_clear(dm,
			WEBKIT_WEBSITE_DATA_COOKIES, 0, NULL, NULL, NULL);
#endif
	}
	return changed;
}

static char *page_admin(GHashTable *params, ToileWindow *tw)
{
	ToilePrefs *prefs = &tw->prefs;
	gboolean saved = FALSE;
	if (params && g_hash_table_size(params) > 0) {
		saved = admin_apply(params, tw);
		if (saved)
			prefs_save(prefs);
	}

	const char *cp = prefs->cookie_policy ? prefs->cookie_policy : "same-origin";
	char *sel_dark  = strcmp(prefs->theme ? prefs->theme : "dark", "dark")  == 0
	                  ? "selected" : "";
	char *sel_light = strcmp(prefs->theme ? prefs->theme : "dark", "light") == 0
	                  ? "selected" : "";
	char *sel_all   = strcmp(cp, "all")         == 0 ? "selected" : "";
	char *sel_same  = strcmp(cp, "same-origin") == 0 ? "selected" : "";
	char *sel_none  = strcmp(cp, "none")        == 0 ? "selected" : "";

	char *home_e   = escape_attr(prefs->home_url   ? prefs->home_url   : "toile://home");
	char *search_e = escape_attr(prefs->search_url ? prefs->search_url : "https://duckduckgo.com/?q=");

	char *html = g_strdup_printf(
		"<!DOCTYPE html><html><head><meta charset='UTF-8'>%s"
		"<title>Settings - Toile</title>%s</head><body>%s<main>"
		"<h1>Settings</h1>"
		"%s"
		"<form method='get' action='toile://admin'>"
		"<section>"
		"<h2>Appearance</h2>"
		"<label>Theme</label>"
		"<select name='theme'>"
		"<option value='dark' %s>Dark</option>"
		"<option value='light' %s>Light</option>"
		"</select>"
		"</section>"
		"<section>"
		"<h2>Browsing</h2>"
		"<label>Home URL</label>"
		"<input type='text' name='home_url' value='%s'>"
		"<label style='margin-top:12px'>Search engine URL "
		"<span class='pill'>%%s = query</span></label>"
		"<input type='text' name='search_url' value='%s'>"
		"</section>"
		"<section>"
		"<h2>Privacy</h2>"
		"<label>Cookie policy</label>"
		"<select name='cookie_policy'>"
		"<option value='all' %s>Accept all</option>"
		"<option value='same-origin' %s>Same-origin only (recommended)</option>"
		"<option value='none' %s>Refuse all</option>"
		"</select>"
		"<p style='margin-top:12px;font-size:.88em;color:var(--muted)'>"
		"<a href='toile://admin?action=clear_cookies&confirm=1'>"
		"Clear all cookies</a></p>"
		"</section>"
		"<br><input type='submit' value='Save settings'>"
		"</form>"
		"</main></body></html>",
		PAGE_CSP, PAGE_CSS, PAGE_NAV,
		saved ? "<div class='banner'>Settings saved.</div>" : "",
		sel_dark, sel_light,
		home_e, search_e,
		sel_all, sel_same, sel_none);

	g_free(home_e);
	g_free(search_e);
	return html;
}

/* ── toile://bookmarks ────────────────────────────────────────────── */

static char *page_bookmarks(void)
{
	GString *body = g_string_new(
		"<!DOCTYPE html><html><head><meta charset='UTF-8'>"
		"<title>Bookmarks - Toile</title>");
	g_string_append(body, PAGE_CSP);
	g_string_append(body, PAGE_CSS);
	g_string_append(body, "</head><body>");
	g_string_append(body, PAGE_NAV);
	g_string_append(body, "<main><h1>Bookmarks</h1>"
		"<table><tr><th>Title</th><th>URL</th></tr>");

	GList *bmarks = bookmarks_list();
	for (GList *l = bmarks; l; l = l->next) {
		ToileBookmark *b = l->data;
		char *title_e = g_markup_escape_text(
			b->title && *b->title ? b->title : b->url, -1);
		char *url_e = g_markup_escape_text(b->url, -1);
		g_string_append_printf(body,
			"<tr><td>%s</td>"
			"<td><a href='%s'>%s</a></td></tr>",
			title_e, url_e, url_e);
		g_free(title_e);
		g_free(url_e);
	}
	g_string_append(body, "</table></main></body></html>");
	return g_string_free(body, FALSE);
}

/* ── toile://history ──────────────────────────────────────────────── */

static char *page_history(GHashTable *params)
{
	const char *action = params ? g_hash_table_lookup(params, "action") : NULL;
	const char *confirm = params ? g_hash_table_lookup(params, "confirm") : NULL;
	gboolean cleared = action && strcmp(action, "clear") == 0 &&
	                   confirm && strcmp(confirm, "1") == 0;
	if (cleared)
		history_clear();

	GString *body = g_string_new(
		"<!DOCTYPE html><html><head><meta charset='UTF-8'>"
		"<title>History - Toile</title>");
	g_string_append(body, PAGE_CSP);
	g_string_append(body, PAGE_CSS);
	g_string_append(body, "</head><body>");
	g_string_append(body, PAGE_NAV);
	g_string_append(body, "<main><h1>History</h1>");

	if (cleared)
		g_string_append(body,
			"<div class='banner'>History cleared.</div>");

	g_string_append(body,
		"<div class='row' style='margin-bottom:20px'>"
		"<a href='toile://history?action=clear&confirm=1' "
		"style='display:inline-block;padding:6px 16px;"
		"background:var(--raised);border:1px solid var(--border);"
		"border-radius:6px;color:var(--accent)'>Clean History</a>"
		"</div>"
		"<table><tr><th>Title</th><th>URL</th></tr>");

	GList *entries = history_recent(200);
	for (GList *l = entries; l; l = l->next) {
		ToileHistEntry *e = l->data;
		const char *t = e->title && *e->title ? e->title : e->url;
		char *title_e = g_markup_escape_text(t, -1);
		char *url_e   = g_markup_escape_text(e->url, -1);
		g_string_append_printf(body,
			"<tr><td>%s</td>"
			"<td><a href='%s'>%s</a></td></tr>",
			title_e, url_e, url_e);
		g_free(title_e);
		g_free(url_e);
	}
	g_list_free(entries);
	g_string_append(body, "</table></main></body></html>");
	return g_string_free(body, FALSE);
}

/* ── toile://blocklist ────────────────────────────────────────────── */

#ifndef ENGINE_SOIE
static char *page_blocklist(GHashTable *params)
{
	/* handle add/remove actions */
	const char *add = g_hash_table_lookup(params, "add");
	const char *del = g_hash_table_lookup(params, "del");
	const char *confirm = g_hash_table_lookup(params, "confirm");
	if (add && *add) adblock_add(add);
	if (del && *del && confirm && strcmp(confirm, "1") == 0)
		adblock_remove(del);
	/* Rebuild the subresource content filter so the change takes effect for
	 * images/scripts/XHR too, not just frame navigations. */
	if ((add && *add) || (del && *del && confirm && strcmp(confirm, "1") == 0))
		webview_refresh_adblock();

	GString *body = g_string_new(
		"<!DOCTYPE html><html><head><meta charset='UTF-8'>"
		"<title>Blocklist - Toile</title>");
	g_string_append(body, PAGE_CSP);
	g_string_append(body, PAGE_CSS);
	g_string_append(body, "</head><body>");
	g_string_append(body, PAGE_NAV);
	g_string_append(body,
		"<main><h1>Blocklist</h1>"
		"<form method='get' action='toile://blocklist' style='margin-bottom:20px'>"
		"<div class='row'>"
		"<input type='text' name='add' placeholder='example.com' style='width:300px'>"
		"<input type='submit' value='Block domain'>"
		"</div></form>"
		"<table><tr><th>Domain</th><th></th></tr>");

	GList *domains = adblock_list();
	for (GList *l = domains; l; l = l->next) {
		const char *d = l->data;
		char *d_e = g_markup_escape_text(d, -1);
		char *d_u = g_uri_escape_string(d, NULL, FALSE);
		g_string_append_printf(body,
			"<tr><td>%s</td>"
			"<td><a href='toile://blocklist?del=%s&confirm=1'>Remove</a></td></tr>",
			d_e, d_u);
		g_free(d_e);
		g_free(d_u);
	}
	g_list_free(domains);
	g_string_append(body, "</table></main></body></html>");
	return g_string_free(body, FALSE);
}
#endif

/* ── toile://downloads ────────────────────────────────────────────── */

static char *page_downloads(void)
{
	GString *body = g_string_new(
		"<!DOCTYPE html><html><head><meta charset='UTF-8'>"
		"<title>Downloads - Toile</title>");
	g_string_append(body, PAGE_CSP);
	g_string_append(body, PAGE_CSS);
	g_string_append(body, "</head><body>");
	g_string_append(body, PAGE_NAV);
	g_string_append(body, "<main><h1>Downloads</h1>"
		"<table><tr><th>File</th><th>Status</th><th>Progress</th></tr>");

	GList *list = downloads_get_active();
	if (!list) {
		g_string_append(body,
			"<tr><td colspan='3' style='color:var(--muted)'>"
			"No downloads.</td></tr>");
	} else {
		for (GList *l = list; l; l = l->next) {
			ToileDownloadInfo *d = l->data;
			char *name_e = g_markup_escape_text(
				d->filename ? d->filename : "unknown", -1);
			char *stat_e = g_markup_escape_text(
				d->status ? d->status : "unknown", -1);
			int pct = (int)(d->fraction * 100.0);
			g_string_append_printf(body,
				"<tr><td>%s</td><td>%s</td><td>%d%%</td></tr>",
				name_e, stat_e, pct);
			g_free(name_e);
			g_free(stat_e);
		}
	}
	g_list_free_full(list, downloads_free_info);

	g_string_append(body, "</table></main></body></html>");
	return g_string_free(body, FALSE);
}

/* ── Dispatcher ───────────────────────────────────────────────────── */

/* Returns the HTML of a toile:// page (caller frees), NULL if none. */
static char *scheme_page(const char *uri, ToileWindow *tw)
{
	/* strip "toile://" prefix, then split host and query */
	const char *rest  = uri + strlen("toile://");
	const char *qmark = strchr(rest, '?');
	char *host  = qmark ? g_strndup(rest, qmark - rest) : g_strdup(rest);
	/* strip trailing slash */
	gsize hlen = strlen(host);
	if (hlen > 0 && host[hlen - 1] == '/')
		host[hlen - 1] = '\0';

	GHashTable *params = parse_query(qmark ? qmark + 1 : NULL);
	char *html = NULL;

	if (strcmp(host, "home") == 0 || strcmp(host, "") == 0)
		html = page_home();
	else if (strcmp(host, "about") == 0)
		html = page_about();
	else if (strcmp(host, "admin") == 0)
		html = page_admin(params, tw);
	else if (strcmp(host, "bookmarks") == 0)
		html = page_bookmarks();
	else if (strcmp(host, "history") == 0)
		html = page_history(params);
	else if (strcmp(host, "downloads") == 0)
		html = page_downloads();
#ifndef ENGINE_SOIE
	else if (strcmp(host, "blocklist") == 0)
		html = page_blocklist(params);
#endif

	g_hash_table_destroy(params);
	g_free(host);
	return html;
}

#ifdef ENGINE_SOIE
/* The handler is one for all windows: a page acts for the active window
 * (or any toile window), never a closed one. */
static ToileWindow *active_window(void)
{
	ToileWindow *found = NULL;
	GList *wins = gtk_window_list_toplevels();
	for (GList *l = wins; l; l = l->next) {
		ToileWindow *tw = g_object_get_data(G_OBJECT(l->data),
		                                    "toile-window");
		if (tw && (!found || gtk_window_is_active(l->data)))
			found = tw;
	}
	g_list_free(wins);
	return found;
}

static GBytes *scheme_cb(const char *uri, char **content_type, gpointer data)
{
	(void)data;
	ToileWindow *tw = active_window();
	if (!tw)
		return NULL;
	char *html = scheme_page(uri, tw);
	if (!html)
		return NULL;   /* Soie shows its error page */
	*content_type = g_strdup("text/html; charset=utf-8");
	return g_bytes_new_take(html, strlen(html));
}

/* ── Public API ───────────────────────────────────────────────────── */

/* Soie has one scheme table for all views: register once. Pages of
 * other schemes cannot load or link to toile:// (like WebKit's
 * display-isolated, see below). */
void scheme_init(ToileContext *ctx, ToileWindow *tw)
{
	static gboolean done = FALSE;
	(void)ctx; (void)tw;
	if (done)
		return;
	soie_view_register_uri_scheme("toile", scheme_cb, NULL);
	done = TRUE;
}
#else
static void scheme_cb(WebKitURISchemeRequest *req, gpointer data)
{
	char *html = scheme_page(webkit_uri_scheme_request_get_uri(req), data);
	if (html) {
		finish_html(req, html);
		g_free(html);
	} else {
		finish_error(req, "Page not found");
	}
}

/* ── Public API ───────────────────────────────────────────────────── */

void scheme_init(WebKitWebContext *ctx, ToileWindow *tw)
{
	/* Isolate toile:// so documents of other schemes (http/https) cannot
	 * embed, navigate to, or otherwise display toile:// URLs. Without this
	 * a remote page could silently trigger state-changing toile:// actions
	 * (settings, clear cookies/history, blocklist) through a hidden iframe
	 * or <img> — a CSRF against the browser's own internal pages. Must be
	 * set before register_uri_scheme. User-initiated navigation (typing in
	 * the URL bar) and links between toile:// pages stay allowed. */
	WebKitSecurityManager *sm = webkit_web_context_get_security_manager(ctx);
	webkit_security_manager_register_uri_scheme_as_display_isolated(sm, "toile");

	webkit_web_context_register_uri_scheme(ctx, "toile",
		scheme_cb, tw, NULL);
}
#endif
