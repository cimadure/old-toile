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

#endif /* ADBLOCK_H */
