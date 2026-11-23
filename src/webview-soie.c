/* webview-soie.c — Soie engine: SoieView in a scrolled window
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What SoieView does not offer yet is stubbed below with a TODO. */

#include <string.h>
#include <glib.h>
#include <glib/gi18n.h>
#include "webview.h"

/* Nothing shared to set up: toile:// is registered by scheme_init(). */
void webview_init(void)
{
}

void webview_apply_cookie_policy(const char *policy)
{
	SoieCookiePolicy p = SOIE_COOKIE_POLICY_NO_THIRD_PARTY;
	if (policy) {
		if (strcmp(policy, "all")  == 0)
			p = SOIE_COOKIE_POLICY_ALL;
		else if (strcmp(policy, "none") == 0)
			p = SOIE_COOKIE_POLICY_NONE;
	}
	soie_view_set_cookie_policy(p);
}

/* Nothing to do: Soie paints in software. */
void webview_apply_hw_accel(const char *policy)
{
	(void)policy;
}

/* No context in Soie: a private view is made with webview_new_private(). */
ToileContext *webview_context(void)
{
	return NULL;
}

static GtkWidget *wrap_in_scroll(GtkWidget *view, SoieView **wv_out)
{
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
	                               GTK_POLICY_AUTOMATIC,
	                               GTK_POLICY_AUTOMATIC);
	gtk_container_add(GTK_CONTAINER(scroll), view);
	if (wv_out)
		*wv_out = SOIE_VIEW(view);
	return scroll;
}

GtkWidget *webview_new(SoieView **wv_out)
{
	return wrap_in_scroll(soie_view_new(), wv_out);
}

/* Cookies in memory only, shared by all private views (as WebKit's
 * ephemeral context). */
GtkWidget *webview_new_private(SoieView **wv_out)
{
	return wrap_in_scroll(g_object_new(SOIE_TYPE_VIEW, "private", TRUE,
	                                   NULL), wv_out);
}

/* toile:// pages, toile://home included, come from scheme.c */
void webview_load_uri(SoieView *wv, const char *uri)
{
	if (!wv || !uri) return;
	soie_view_load_uri(wv, uri);
}

/* ── Engine-neutral accessors ────────────────────────────────────── */

const char *webview_get_uri(SoieView *wv)
{
	return soie_view_get_uri(wv);
}

const char *webview_get_title(SoieView *wv)
{
	return soie_view_get_title(wv);
}

gboolean webview_can_go_back(SoieView *wv)
{
	return soie_view_can_go_back(wv);
}

gboolean webview_can_go_forward(SoieView *wv)
{
	return soie_view_can_go_forward(wv);
}

void webview_go_back(SoieView *wv)
{
	soie_view_go_back(wv);
}

void webview_go_forward(SoieView *wv)
{
	soie_view_go_forward(wv);
}

void webview_reload(SoieView *wv)
{
	soie_view_reload(wv);
}

double webview_get_zoom(SoieView *wv)
{
	return soie_view_get_zoom_level(wv);
}

void webview_snapshot(SoieView *wv, const char *path,
                      ToileSnapshotFunc done, gpointer data)
{
	GtkWidget *w = GTK_WIDGET(wv);
	int width  = gtk_widget_get_allocated_width(w);
	int height = gtk_widget_get_allocated_height(w);
	int scale  = gtk_widget_get_scale_factor(w);
	gboolean ok = FALSE;

	if (width > 0 && height > 0) {
		cairo_surface_t *s = cairo_image_surface_create(
			CAIRO_FORMAT_RGB24, width * scale, height * scale);
		cairo_surface_set_device_scale(s, scale, scale);
		cairo_t *cr = cairo_create(s);
		gtk_widget_draw(w, cr);
		cairo_destroy(cr);
		ok = cairo_surface_write_to_png(s, path) == CAIRO_STATUS_SUCCESS;
		cairo_surface_destroy(s);
	}
	done(ok, path, data);
}

void webview_set_zoom(SoieView *wv, double zoom)
{
	soie_view_set_zoom_level(wv, zoom);
}

/* ── Find in page ────────────────────────────────────────────────── */

/* soie_view_find() wants the text for next/previous too: keep it on the
 * view, with the label the count goes to. */
void webview_find(SoieView *wv, const char *text, int dir)
{
	GtkWidget *lbl = g_object_get_data(G_OBJECT(wv), "toile-find-label");
	if (dir == 0) {
		g_object_set_data_full(G_OBJECT(wv), "toile-find-text",
		                       g_strdup(text ? text : ""), g_free);
	} else {
		text = g_object_get_data(G_OBJECT(wv), "toile-find-text");
	}
	if (!text || !*text) {
		soie_view_find(wv, NULL, 0, NULL);
		return;
	}

	int cur = 0;
	int n = soie_view_find(wv, text, dir, &cur);
	if (!lbl)
		return;
	if (n > 0) {
		char *s = g_strdup_printf(_("%d of %d"), cur, n);
		gtk_label_set_text(GTK_LABEL(lbl), s);
		g_free(s);
	} else {
		gtk_label_set_text(GTK_LABEL(lbl), _("No matches"));
	}
}

void webview_find_set_label(SoieView *wv, GtkWidget *label)
{
	g_object_set_data(G_OBJECT(wv), "toile-find-label", label);
}
