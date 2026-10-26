/* config.def.h — compile-time defaults for Toile
 * Copy to config.h and edit; config.h is never committed.
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef CONFIG_DEF_H
#define CONFIG_DEF_H

/* Home page loaded on startup and new tabs.
 * toile://home is served by the built-in URI scheme handler from
 * data/homepage.html (dev) or $(PREFIX)/share/toile/homepage.html. */
#define HOME_URL   "toile://home"

/* Initial window geometry */
#define WIN_WIDTH  1024
#define WIN_HEIGHT 768

/* Window title suffix */
#define WIN_TITLE  "Toile"

/* Search engine used when the URL bar input is not a URI.
 * The query string (URL-encoded) is appended directly. Soie does not
 * run the DuckDuckGo JS app: it gets the HTML version. */
#ifdef ENGINE_SOIE
#define SEARCH_URL "https://html.duckduckgo.com/html/?q="
#else
#define SEARCH_URL "https://duckduckgo.com/?q="
#endif

#endif /* CONFIG_DEF_H */
