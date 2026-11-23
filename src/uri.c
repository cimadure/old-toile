/* uri.c — engine-neutral helpers: data files, homepage, URL bar input
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include "webview.h"
#include "config.h"

#ifndef PREFIX
#define PREFIX "/usr/local"
#endif

static char *search_url = NULL;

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

/* ── Homepage (shared cache for load_html + scheme handler) ─────── */

static char *home_html_cache = NULL;

const char *webview_get_homepage_html(void)
{
	if (!home_html_cache) {
		/* fr_FR.UTF-8, fr_FR, fr.UTF-8, fr... then C: the English one */
		const char * const *langs = g_get_language_names();
		char *path = NULL;

		for (int i = 0; langs[i] && strcmp(langs[i], "C"); i++) {
			char *name = g_strdup_printf("homepage.%s.html", langs[i]);
			path = find_data_file(name);
			g_free(name);
			if (g_file_test(path, G_FILE_TEST_EXISTS))
				break;
			g_free(path);
			path = NULL;
		}
		if (!path)
			path = find_data_file("homepage.html");
		g_file_get_contents(path, &home_html_cache, NULL, NULL);
		g_free(path);
		if (!home_html_cache)
			home_html_cache = g_strdup("");

		/* The version shown on the page comes from config.mk */
		char **parts = g_strsplit(home_html_cache, "@VERSION@", -1);
		g_free(home_html_cache);
		home_html_cache = g_strjoinv(VERSION, parts);
		g_strfreev(parts);
	}
	return home_html_cache;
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
