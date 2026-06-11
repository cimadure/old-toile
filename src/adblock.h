/* adblock.h — simple domain blocklist
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ADBLOCK_H
#define ADBLOCK_H

#include <glib.h>

void     adblock_init(void);
void     adblock_shutdown(void);
gboolean adblock_should_block(const char *uri);
void     adblock_add(const char *domain);
void     adblock_remove(const char *domain);
GList   *adblock_list(void);  /* sorted list of blocked domains; caller frees the GList */

/* Build a WebKit content-blocker JSON ruleset from the current blocklist,
 * blocking every resource (subresources included) whose host is a blocked
 * domain or a subdomain of one. Returns a newly-allocated string the caller
 * must g_free(), or NULL when the blocklist is empty. */
char    *adblock_build_json_rules(void);

#endif /* ADBLOCK_H */
