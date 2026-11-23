/* downloads.c — download manager panel
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include <glib/gi18n.h>
#include <gtk/gtk.h>
#include "downloads.h"
#include "webview.h"
#include "window.h"

/* The engine's download object: Soie hands it out per view, WebKit per
 * context. */
#ifdef ENGINE_SOIE
typedef SoieDownload ToileDownload;
#else
typedef WebKitDownload ToileDownload;
#endif

static int    active_downloads = 0;
static GList *active_dl_list  = NULL;  /* list of ToileDownloadInfo* */

typedef struct {
	GtkWidget      *row;
	GtkWidget      *name_label;
	GtkWidget      *progress_bar;
	GtkWidget      *status_label;
	ToileDownload  *dl;
	ToileWindow    *tw;
	double          last_fraction;
} DlRow;

static void add_class(GtkWidget *w, const char *cls)
{
	gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
}

static void dl_remove_from_active(ToileDownload *dl)
{
	ToileDownloadInfo *info = g_object_get_data(G_OBJECT(dl), "dl-info");
	if (!info) return;
	active_dl_list = g_list_remove(active_dl_list, info);
	downloads_free_info(info);
	g_object_set_data(G_OBJECT(dl), "dl-info", NULL);
}

static void check_hide_bar(ToileWindow *tw)
{
	if (active_downloads <= 0) {
		active_downloads = 0;
		gtk_widget_hide(tw->downloads_bar);
	}
}

static gboolean hide_bar_timeout(gpointer data)
{
	ToileWindow *tw = data;
	check_hide_bar(tw);
	return G_SOURCE_REMOVE;
}

static void on_cancel_clicked(GtkButton *btn, gpointer data)
{
	(void)btn;
	DlRow *dr = data;
#ifdef ENGINE_SOIE
	soie_download_cancel(dr->dl);
#else
	webkit_download_cancel(dr->dl);
#endif
	dl_remove_from_active(dr->dl);
	GtkWidget *dl_list = g_object_get_data(G_OBJECT(dr->tw->downloads_bar),
	                                        "dl-list");
	if (dl_list)
		gtk_widget_destroy(dr->row);
	if (active_downloads > 0)
		active_downloads--;
	check_hide_bar(dr->tw);
}

static void dl_progress(ToileDownload *dl, DlRow *dr, guint64 received,
                        gint64 total)
{
	if (total > 0) {
		double f = (double)received / (double)total;
		ToileDownloadInfo *info = g_object_get_data(G_OBJECT(dl), "dl-info");
		if (info) info->fraction = f;
		if (f - dr->last_fraction >= 0.01) {
			dr->last_fraction = f;
			gtk_progress_bar_set_fraction(
				GTK_PROGRESS_BAR(dr->progress_bar), f);
		}
	} else {
		gtk_progress_bar_pulse(GTK_PROGRESS_BAR(dr->progress_bar));
	}

	char *s;
	if (total > 0) {
		double rmb = received / (1024.0 * 1024.0);
		double tmb = total    / (1024.0 * 1024.0);
		s = g_strdup_printf("%.1f / %.1f MB", rmb, tmb);
	} else if (received >= 1024 * 1024) {
		s = g_strdup_printf("%.1f MB", received / (1024.0 * 1024.0));
	} else {
		s = g_strdup_printf("%"G_GUINT64_FORMAT" KB", received / 1024);
	}
	gtk_label_set_text(GTK_LABEL(dr->status_label), s);
	g_free(s);
}

#ifdef ENGINE_SOIE
static void on_received_data(ToileDownload *dl, gpointer data)
{
	dl_progress(dl, data, soie_download_get_received_data_length(dl),
	            soie_download_get_content_length(dl));
}
#else
static void on_received_data(WebKitDownload *dl, guint64 chunk, gpointer data)
{
	(void)chunk;
	WebKitURIResponse *resp = webkit_download_get_response(dl);
	dl_progress(dl, data, webkit_download_get_received_data_length(dl),
	            resp ? (gint64)webkit_uri_response_get_content_length(resp) : -1);
}
#endif

static void on_finished(ToileDownload *dl, gpointer data)
{
	(void)dl;
	DlRow *dr = data;
	gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(dr->progress_bar), 1.0);
	gtk_label_set_text(GTK_LABEL(dr->status_label), _("Done"));
	dl_remove_from_active(dl);
	if (active_downloads > 0)
		active_downloads--;
	g_timeout_add_seconds(3, hide_bar_timeout, dr->tw);
}

#ifdef ENGINE_SOIE
static void on_failed(ToileDownload *dl, const char *error, gpointer data)
{
	DlRow *dr = data;
	gtk_label_set_text(GTK_LABEL(dr->status_label),
	                   error ? error : _("Failed"));
#else
static void on_failed(WebKitDownload *dl, GError *error, gpointer data)
{
	DlRow *dr = data;
	gtk_label_set_text(GTK_LABEL(dr->status_label),
	                   error ? error->message : _("Failed"));
#endif
	dl_remove_from_active(dl);
	if (active_downloads > 0)
		active_downloads--;
	g_timeout_add_seconds(3, hide_bar_timeout, dr->tw);
}

static void on_created_destination(ToileDownload *dl, const char *dest,
                                   gpointer data)
{
	(void)dl;
	DlRow *dr = data;
	char *base = g_path_get_basename(dest);
	gtk_label_set_text(GTK_LABEL(dr->name_label), base);
	ToileDownloadInfo *info = g_object_get_data(G_OBJECT(dl), "dl-info");
	if (info) {
		g_free(info->filename);
		info->filename = g_strdup(base);
	}
	g_free(base);
}

static void on_dl_row_destroy(gpointer data, GObject *dead_row)
{
	(void)dead_row;
	DlRow *dr = data;
	if (dr->dl) {
		g_signal_handlers_disconnect_by_data(dr->dl, dr);
#ifdef ENGINE_SOIE
		g_object_unref(dr->dl);
#endif
		dr->dl = NULL;
	}
	dr->tw = NULL;
}

#ifndef ENGINE_SOIE
static gboolean on_decide_destination(WebKitDownload *dl,
                                      const char *suggested, gpointer data)
{
	(void)data;
	const char *dl_dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
	if (!dl_dir)
		dl_dir = g_get_home_dir();

	g_mkdir_with_parents(dl_dir, 0755);

	/* Force a safe basename — strip any path traversal */
	char *base = g_path_get_basename(suggested ? suggested : "");
	if (!base || *base == '\0' || strcmp(base, ".") == 0 ||
	    strcmp(base, "..") == 0) {
		g_free(base);
		base = g_strdup("download");
	}
	for (char *p = base; *p; p++) {
		if (*p == '/' || *p == '\\')
			*p = '_';
	}

	char *dest = g_build_filename(dl_dir, base, NULL);

	/* Don't silently overwrite an existing file — a malicious page must not
	 * be able to clobber ~/Downloads/<name>. Append " (N)" before the
	 * extension until we find a free name. */
	if (g_file_test(dest, G_FILE_TEST_EXISTS)) {
		const char *dot = strrchr(base, '.');
		char *stem = (dot && dot != base) ? g_strndup(base, dot - base)
		                                  : g_strdup(base);
		char *ext  = (dot && dot != base) ? g_strdup(dot) : g_strdup("");
		for (int i = 1; i < 10000; i++) {
			g_free(dest);
			char *cand = g_strdup_printf("%s (%d)%s", stem, i, ext);
			dest = g_build_filename(dl_dir, cand, NULL);
			g_free(cand);
			if (!g_file_test(dest, G_FILE_TEST_EXISTS))
				break;
		}
		g_free(stem);
		g_free(ext);
	}

	webkit_download_set_destination(dl, dest);
	g_free(dest);
	g_free(base);
	return TRUE;
}
#endif

static DlRow *make_dl_row(ToileWindow *tw, ToileDownload *dl)
{
	DlRow *dr = g_new0(DlRow, 1);
	dr->dl    = dl;
	dr->tw    = tw;

	/* Add to public info list — lifecycle managed by active_dl_list */
	ToileDownloadInfo *info = g_new0(ToileDownloadInfo, 1);
	info->filename  = NULL;
	info->status    = g_strdup("downloading");
	info->fraction  = 0.0;
	g_object_set_data(G_OBJECT(dl), "dl-info", info);
	active_dl_list = g_list_prepend(active_dl_list, info);

	dr->row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	add_class(dr->row, "toile-dl-row");

	dr->name_label = gtk_label_new(_("Downloading…"));
	gtk_label_set_ellipsize(GTK_LABEL(dr->name_label), PANGO_ELLIPSIZE_MIDDLE);
	gtk_widget_set_size_request(dr->name_label, 200, -1);
	gtk_label_set_xalign(GTK_LABEL(dr->name_label), 0.0f);

	dr->progress_bar = gtk_progress_bar_new();
	gtk_widget_set_size_request(dr->progress_bar, 160, -1);

	dr->status_label = gtk_label_new("0%");
	gtk_label_set_xalign(GTK_LABEL(dr->status_label), 0.0f);

	GtkWidget *cancel_btn = gtk_button_new_with_label("×");
	add_class(cancel_btn, "toile-btn");
	gtk_button_set_relief(GTK_BUTTON(cancel_btn), GTK_RELIEF_NONE);

	gtk_box_pack_start(GTK_BOX(dr->row), dr->name_label,    FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(dr->row), dr->progress_bar,  FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(dr->row), dr->status_label,  FALSE, FALSE, 0);
	gtk_box_pack_end  (GTK_BOX(dr->row), cancel_btn,        FALSE, FALSE, 0);

	g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), dr);
#ifdef ENGINE_SOIE
	/* The view owns the download: keep it while the row shows it. Its
	 * destination is known already, the file comes there at the end. */
	g_object_ref(dl);
	g_signal_connect(dl, "progress",      G_CALLBACK(on_received_data), dr);
	on_created_destination(dl, soie_download_get_destination(dl), dr);
#else
	g_signal_connect(dl, "received-data", G_CALLBACK(on_received_data), dr);
	g_signal_connect(dl, "created-destination",
	                 G_CALLBACK(on_created_destination), dr);
#endif
	g_signal_connect(dl, "finished",  G_CALLBACK(on_finished),  dr);
	g_signal_connect(dl, "failed",    G_CALLBACK(on_failed),    dr);

	/* Disconnect download signals before dr is freed */
	g_object_weak_ref(G_OBJECT(dr->row), on_dl_row_destroy, dr);
	g_object_set_data_full(G_OBJECT(dr->row), "dl-row-data", dr, g_free);
	return dr;
}

/* Soie: emitted by the view, destination already free in ~/Downloads
 * (or $XDG_DOWNLOAD_DIR), file name made safe by Soie.
 * WebKit: emitted by the context, destination decided below. */
#ifdef ENGINE_SOIE
static void on_download_started(ToileView *wv, ToileDownload *dl,
                                gpointer data)
{
	(void)wv;
	ToileWindow *tw = data;

	active_downloads++;
	gtk_widget_show(tw->downloads_bar);
#else
static void on_download_started(WebKitWebContext *ctx, WebKitDownload *dl,
                                gpointer data)
{
	(void)ctx;
	ToileWindow *tw = data;

	active_downloads++;
	gtk_widget_show(tw->downloads_bar);

	g_signal_connect(dl, "decide-destination",
	                 G_CALLBACK(on_decide_destination), tw);
#endif

	DlRow *dr = make_dl_row(tw, dl);

	GtkWidget *dl_list = g_object_get_data(G_OBJECT(tw->downloads_bar),
	                                        "dl-list");
	if (dl_list) {
		gtk_box_pack_start(GTK_BOX(dl_list), dr->row, FALSE, FALSE, 0);
		gtk_widget_show_all(dr->row);
	}
}

#ifdef ENGINE_SOIE
void downloads_init(ToileWindow *tw)
{
	(void)tw;
}

void downloads_attach_view(ToileWindow *tw, ToileView *wv)
{
	g_signal_connect(wv, "download-started",
	                 G_CALLBACK(on_download_started), tw);
}
#else
void downloads_init(ToileWindow *tw)
{
	g_signal_connect(webview_context(), "download-started",
	                 G_CALLBACK(on_download_started), tw);
}
#endif

/* ── Public API: snapshot of active downloads ─────────────────────── */

GList *downloads_get_active(void)
{
	GList *result = NULL;
	for (GList *l = active_dl_list; l; l = l->next) {
		ToileDownloadInfo *src = l->data;
		ToileDownloadInfo *cpy = g_new0(ToileDownloadInfo, 1);
		cpy->filename  = g_strdup(src->filename);
		cpy->status    = g_strdup(src->status);
		cpy->fraction  = src->fraction;
		result = g_list_prepend(result, cpy);
	}
	return g_list_reverse(result);
}

void downloads_shutdown(void)
{
	g_list_free_full(active_dl_list, downloads_free_info);
	active_dl_list = NULL;
	active_downloads = 0;
}

void downloads_free_info(gpointer info)
{
	ToileDownloadInfo *d = info;
	if (!d) return;
	g_free(d->filename);
	g_free(d->status);
	g_free(d);
}
