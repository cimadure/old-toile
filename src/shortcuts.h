/* shortcuts.h — keyboard shortcut handling
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef SHORTCUTS_H
#define SHORTCUTS_H

#include <gtk/gtk.h>
#include "window.h"
#include "webview.h"

/* Connect all keyboard shortcuts to the top-level window. */
void shortcuts_connect(ToileWindow *tw);

/* Ctrl+Left / Ctrl+Right of a tab's view, after the view had them. */
void shortcuts_attach_view(GtkWidget *scroll, ToileView *wv);

#endif /* SHORTCUTS_H */
