/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_CONFIG_H
#define GPS_GPD_CONFIG_H

#include <ctui/theme.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define GPS_GPD_BINDING_KEYS 4

typedef enum gps_gpd_action {
	GPS_GPD_ACT_HELP,
	GPS_GPD_ACT_QUIT,
	GPS_GPD_ACT_ZOOM_IN,
	GPS_GPD_ACT_ZOOM_OUT,
	GPS_GPD_ACT_ZOOM_RESET,
	GPS_GPD_ACT_FOLLOW,
	GPS_GPD_ACT_FULLSCREEN,
	GPS_GPD_ACT_PAN_LEFT,
	GPS_GPD_ACT_PAN_RIGHT,
	GPS_GPD_ACT_PAN_UP,
	GPS_GPD_ACT_PAN_DOWN,
	GPS_GPD_ACT_COUNT
} gps_gpd_action;

typedef struct gps_gpd_binding {
	int keys[GPS_GPD_BINDING_KEYS];
	size_t count;
	char label[128]; /* "F1 / ?", or "Disabled" */
} gps_gpd_binding;

typedef struct gps_gpd_config {
	gps_gpd_binding bindings[GPS_GPD_ACT_COUNT];
	ctui_palette palette;
	ctui_style style;
	int foreground, background;
	char path[4096]; /* the file that was read, empty for the defaults */
} gps_gpd_config;

void gps_gpd_config_default(gps_gpd_config *config);

/*
 * The defaults, overridden by $XDG_CONFIG_HOME/gps-gpd/config.toml (or
 * ~/.config/gps-gpd/config.toml) when it exists. False with a message in
 * error when the file cannot be read or is invalid.
 */
bool gps_gpd_config_load(gps_gpd_config *config, char *error, size_t cap);

/* The action bound to key, or GPS_GPD_ACT_COUNT. */
gps_gpd_action gps_gpd_config_action(const gps_gpd_config *config, int key);

/* The key code of a shortcut name ("Ctrl+Q", "F1", "PageUp", "q"), or -1. */
int gps_gpd_config_key(const char *name);

/* Installs the palette and the colours; call after newterm(). */
void gps_gpd_config_apply(gps_gpd_config *config);

/* Writes the default configuration as TOML. */
void gps_gpd_config_dump(FILE *out);

#endif /* GPS_GPD_CONFIG_H */
