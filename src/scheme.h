/* scheme.h — toile:// internal URI scheme handler
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef SCHEME_H
#define SCHEME_H

#include "webview.h"
#include "window.h"

/* Register the toile:// scheme on ctx. Call from window_new() after prefs
 * are loaded. tw is used by toile://admin for live settings apply. */
void scheme_init(ToileContext *ctx, ToileWindow *tw);

#endif /* SCHEME_H */
