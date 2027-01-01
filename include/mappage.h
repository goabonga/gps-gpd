/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_MAPPAGE_H
#define GPS_GPD_MAPPAGE_H

#include "snapshot.h"

#include <ctui/map.h>
#include <stdbool.h>
#include <stddef.h>

/*
 * A world map with a marker where the receiver is, drawn in a frame. While
 * the position is followed, a map that is zoomed in stays centred on it;
 * moving the map stops following.
 *
 * The map is no wider than the world is, which leaves the sides of a wide
 * panel empty. Filling the panel, the world is as wide as it at least, and
 * cut at the top and at the bottom.
 */
struct gps_gpd_mappage {
	ctui_map map;
	/* The marker of the position, and the lines of its bubble. */
	ctui_map_marker marker;
	char text[64];
	bool has_position;
	double latitude, longitude;
	bool following;
	bool filling;
};

/* The whole world, the position followed. */
void gps_gpd_mappage_init(struct gps_gpd_mappage *page);
void gps_gpd_mappage_free(struct gps_gpd_mappage *page);

/* Moves the marker to the position of a snapshot, or removes it when the
 * snapshot has none. */
void gps_gpd_mappage_update(struct gps_gpd_mappage *page,
			    const struct gps_gpd_snapshot *snapshot);

/* What the last row of the page says. */
void gps_gpd_mappage_summary(const struct gps_gpd_mappage *page, char *out,
			     size_t size);

/* The least height and width of a panel to be drawn. */
#define GPS_GPD_MAPPAGE_HEIGHT_MIN 6
#define GPS_GPD_MAPPAGE_WIDTH_MIN 20

/* The columns of a panel of height rows that shows the whole world, the
 * least width at least. */
int gps_gpd_mappage_width(int height);

/*
 * Draws the panel of height lines and width columns at (y, x): the map in a
 * frame and, on the last line of the frame, the summary.
 */
void gps_gpd_mappage_draw(struct gps_gpd_mappage *page, int y, int x,
			  int height, int width);

/* Whether the cell (my, mx) is on the map of the panel at (y, x). */
bool gps_gpd_mappage_hit(const struct gps_gpd_mappage *page, int y, int x,
			 int height, int width, int my, int mx);

/* Fills the panel, of height lines and width columns until now, or stops
 * filling it: the widest view is then the whole world again. */
void gps_gpd_mappage_fill(struct gps_gpd_mappage *page, bool filling,
			  int height, int width);

/* Zooms in (steps > 0) or out around the centre of the map of a panel of
 * height lines and width columns; 0 shows the whole world again. */
void gps_gpd_mappage_zoom(struct gps_gpd_mappage *page, int steps, int height,
			  int width);

/* Moves the map by a step east (dx > 0) or west, south (dy > 0) or north,
 * and stops following the position. */
void gps_gpd_mappage_pan(struct gps_gpd_mappage *page, int dx, int dy,
			 int height, int width);

/* Follows the position, or stops following it. */
void gps_gpd_mappage_follow(struct gps_gpd_mappage *page, bool following);

/* A click at the cell (my, mx): on the marker it shows the bubble of the
 * position, elsewhere on the map it hides it. */
void gps_gpd_mappage_press(struct gps_gpd_mappage *page, int y, int x,
			   int height, int width, int my, int mx);

/* The wheel zooms in (steps > 0) or out, around the cell (my, mx) or, while
 * the position is followed, around the centre. */
void gps_gpd_mappage_wheel(struct gps_gpd_mappage *page, int y, int x,
			   int height, int width, int my, int mx, int steps);

#endif /* GPS_GPD_MAPPAGE_H */
