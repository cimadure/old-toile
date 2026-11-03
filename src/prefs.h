/* prefs.h — runtime preferences interface
 * SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef PREFS_H
#define PREFS_H

typedef struct {
	char *home_url;
	char *search_url;
	char *cookie_policy;  /* "all" | "same-origin" | "none" */
	char *theme;
	char *hw_accel;       /* "on-demand" | "never" | "always" */
	int   win_width;
	int   win_height;
	int   win_maximized;
} ToilePrefs;

void prefs_load(ToilePrefs *p);
void prefs_save(ToilePrefs *p);
void prefs_schedule_save(ToilePrefs *p);
void prefs_free(ToilePrefs *p);

#endif /* PREFS_H */
