/* downloads.c — download manager panel
 * SPDX-License-Identifier: GPL-3.0-or-later */

#include <string.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include "downloads.h"
#include "webview.h"
#include "window.h"

static int active_downloads = 0;

typedef struct {
	GtkWidget      *row;
	GtkWidget      *name_label;
	GtkWidget      *progress_bar;
	GtkWidget      *status_label;
	WebKitDownload *dl;
	ToileWindow    *tw;
	double          last_fraction;
} DlRow;

static void add_class(GtkWidget *w, const char *cls)
{
	gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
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
	webkit_download_cancel(dr->dl);
	GtkWidget *dl_list = g_object_get_data(G_OBJECT(dr->tw->downloads_bar),
	                                        "dl-list");
	if (dl_list)
		gtk_widget_destroy(dr->row);
	active_downloads--;
	check_hide_bar(dr->tw);
}

static void on_received_data(WebKitDownload *dl, guint64 chunk, gpointer data)
{
	(void)chunk;
	DlRow *dr = data;

	guint64 received = webkit_download_get_received_data_length(dl);
	WebKitURIResponse *resp = webkit_download_get_response(dl);
	gint64 total = resp ? (gint64)webkit_uri_response_get_content_length(resp) : -1;

	if (total > 0) {
		double f = (double)received / (double)total;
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

static void on_finished(WebKitDownload *dl, gpointer data)
{
	(void)dl;
	DlRow *dr = data;
	gtk_label_set_text(GTK_LABEL(dr->status_label), "Done");
	active_downloads--;
	g_timeout_add_seconds(3, hide_bar_timeout, dr->tw);
}

static void on_failed(WebKitDownload *dl, GError *error, gpointer data)
{
	(void)dl;
	DlRow *dr = data;
	gtk_label_set_text(GTK_LABEL(dr->status_label),
	                   error ? error->message : "Failed");
	active_downloads--;
	g_timeout_add_seconds(3, hide_bar_timeout, dr->tw);
}

static void on_created_destination(WebKitDownload *dl, const char *dest,
                                   gpointer data)
{
	(void)dl;
	DlRow *dr = data;
	char *base = g_path_get_basename(dest);
	gtk_label_set_text(GTK_LABEL(dr->name_label), base);
	g_free(base);
}

static gboolean on_decide_destination(WebKitDownload *dl,
                                      const char *suggested, gpointer data)
{
	(void)data;
	const char *dl_dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
	if (!dl_dir)
		dl_dir = g_get_home_dir();

	g_mkdir_with_parents(dl_dir, 0755);

	char *dest = g_build_filename(dl_dir, suggested, NULL);
	webkit_download_set_destination(dl, dest);
	g_free(dest);
	return TRUE;
}

static DlRow *make_dl_row(ToileWindow *tw, WebKitDownload *dl)
{
	DlRow *dr = g_new0(DlRow, 1);
	dr->dl    = dl;
	dr->tw    = tw;

	dr->row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	add_class(dr->row, "toile-dl-row");

	dr->name_label = gtk_label_new("Downloading…");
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
	g_signal_connect(dl, "received-data", G_CALLBACK(on_received_data), dr);
	g_signal_connect(dl, "finished",  G_CALLBACK(on_finished),  dr);
	g_signal_connect(dl, "failed",    G_CALLBACK(on_failed),    dr);
	g_signal_connect(dl, "created-destination",
	                 G_CALLBACK(on_created_destination), dr);

	/* Free dr when row is destroyed */
	g_object_set_data_full(G_OBJECT(dr->row), "dl-row-data", dr, g_free);
	return dr;
}

static void on_download_started(WebKitWebContext *ctx, WebKitDownload *dl,
                                gpointer data)
{
	(void)ctx;
	ToileWindow *tw = data;

	active_downloads++;
	gtk_widget_show(tw->downloads_bar);

	g_signal_connect(dl, "decide-destination",
	                 G_CALLBACK(on_decide_destination), tw);

	DlRow *dr = make_dl_row(tw, dl);

	GtkWidget *dl_list = g_object_get_data(G_OBJECT(tw->downloads_bar),
	                                        "dl-list");
	if (dl_list) {
		gtk_box_pack_start(GTK_BOX(dl_list), dr->row, FALSE, FALSE, 0);
		gtk_widget_show_all(dr->row);
	}
}

void downloads_init(ToileWindow *tw)
{
	g_signal_connect(webview_context(), "download-started",
	                 G_CALLBACK(on_download_started), tw);
}
