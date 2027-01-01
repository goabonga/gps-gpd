/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "help.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const gps_gpd_config *bound;
static gps_gpd_config defaults;
static ctui_help_entry general[3], map[9];
static const ctui_help_group groups[] = {
    {"General", general, COUNT(general)},
    {"Map", map, COUNT(map)},
};

/* The bound configuration, or the defaults. */
static const gps_gpd_config *config(void)
{
	if (bound)
		return bound;
	if (!defaults.bindings[GPS_GPD_ACT_QUIT].count)
		gps_gpd_config_default(&defaults);
	return &defaults;
}

void gps_gpd_help_bind(const gps_gpd_config *c)
{
	bound = c;
}

void gps_gpd_help_open(gps_gpd_help *help)
{
	const gps_gpd_config *c = config();

	general[0] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_HELP].label,
				       "Show the keyboard shortcuts"};
	general[1] = (ctui_help_entry){"Esc", "Close the shortcuts"};
	general[2] =
	    (ctui_help_entry){c->bindings[GPS_GPD_ACT_QUIT].label, "Quit"};
	map[0] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_ZOOM_IN].label,
				   "Zoom the map in"};
	map[1] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_ZOOM_OUT].label,
				   "Zoom the map out"};
	map[2] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_ZOOM_RESET].label,
				   "Show the whole world again"};
	map[3] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_FOLLOW].label,
				   "Follow the position or not"};
	map[4] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_FULLSCREEN].label,
				   "Show the map alone or not"};
	map[5] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_PAN_LEFT].label,
				   "Move the map west"};
	map[6] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_PAN_RIGHT].label,
				   "Move the map east"};
	map[7] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_PAN_UP].label,
				   "Move the map north"};
	map[8] = (ctui_help_entry){c->bindings[GPS_GPD_ACT_PAN_DOWN].label,
				   "Move the map south"};
	ctui_helpview_init(&help->view, groups, COUNT(groups));
	help->view.title = "Keyboard shortcuts";
	help->open = true;
}

void gps_gpd_help_key(gps_gpd_help *help, int key, int lines, int cols)
{
	if (!help->open)
		return;
	if (gps_gpd_config_action(config(), key) == GPS_GPD_ACT_HELP ||
	    ctui_helpview_key(&help->view, key, lines, cols) !=
		CTUI_DIALOG_OPEN)
		help->open = false;
}

void gps_gpd_help_mouse(gps_gpd_help *help, int y, int x, mmask_t bstate,
			int lines, int cols)
{
	if (!help->open)
		return;
	if (bstate & (BUTTON1_PRESSED | BUTTON1_CLICKED)) {
		if (ctui_helpview_click(&help->view, lines, cols, y, x) !=
		    CTUI_DIALOG_OPEN)
			help->open = false;
	} else if (bstate & BUTTON4_PRESSED) {
		ctui_helpview_wheel(&help->view, lines, cols, -1);
	} else if (bstate & BUTTON5_PRESSED) {
		ctui_helpview_wheel(&help->view, lines, cols, 1);
	}
}

void gps_gpd_help_draw(const gps_gpd_help *help)
{
	if (help->open)
		ctui_helpview_draw(&help->view);
}
