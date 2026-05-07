/* shortcuts.h — keyboard shortcut handling
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef SHORTCUTS_H
#define SHORTCUTS_H

#include <gtk/gtk.h>
#include "window.h"

/* Connect all keyboard shortcuts to the top-level window. */
void shortcuts_connect(ToileWindow *tw);

#endif /* SHORTCUTS_H */
