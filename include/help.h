/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_HELP_H
#define GPS_GPD_HELP_H

#include "config.h"

#include <ctui/helpview.h>
#include <curses.h>
#include <stdbool.h>

/* The keyboard shortcuts dialog, opened with F1 or ?. */
typedef struct gps_gpd_help {
	ctui_helpview view;
	bool open;
} gps_gpd_help;

/* Lists the shortcuts of config from now on (NULL: the defaults); config
 * must outlive the dialog. */
void gps_gpd_help_bind(const gps_gpd_config *config);

/* Opens the dialog, scrolled to the top. */
void gps_gpd_help_open(gps_gpd_help *help);

/* Feeds a key to the open dialog: the help shortcuts, Esc, Enter, q, ? and
 * Ctrl-C close it, the others scroll it. */
void gps_gpd_help_key(gps_gpd_help *help, int key, int lines, int cols);

/* Feeds a mouse event at screen cell (y, x): a left press on the close
 * button closes the dialog, the wheel scrolls it. */
void gps_gpd_help_mouse(gps_gpd_help *help, int y, int x, mmask_t bstate,
			int lines, int cols);

void gps_gpd_help_draw(const gps_gpd_help *help);

#endif /* GPS_GPD_HELP_H */
