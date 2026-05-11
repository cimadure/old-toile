/* scheme.h — toile:// internal URI scheme handler
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef SCHEME_H
#define SCHEME_H

#include <webkit2/webkit2.h>
#include "prefs.h"

/* Register the toile:// scheme on ctx. Must be called in webview_init()
 * before any view is created. prefs is used by toile://admin. */
void scheme_init(WebKitWebContext *ctx, ToilePrefs *prefs);

#endif /* SCHEME_H */
