/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "mappage.h"

#include <ctui/ctui.h>
#include <curses.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

void gps_gpd_mappage_init(struct gps_gpd_mappage *page)
{
	memset(page, 0, sizeof(*page));
	ctui_map_init(&page->map);
	page->marker.title = "Position";
	page->marker.text = page->text;
	page->following = true;
}

void gps_gpd_mappage_free(struct gps_gpd_mappage *page)
{
	ctui_map_free(&page->map);
}

void gps_gpd_mappage_update(struct gps_gpd_mappage *page,
			    const struct gps_gpd_snapshot *s)
{
	bool has = s->has_device && s->has_fix &&
		   s->device.state == GPS_GPD_DEVICE_READING &&
		   (s->fix.has & GPS_GPD_FIX_POSITION);

	if (has) {
		page->latitude = s->fix.latitude;
		page->longitude = s->fix.longitude;
		/* The map reads the marker where it is: moving it keeps its
		 * selection and its bubble. */
		page->marker.lat = page->latitude;
		page->marker.lon = page->longitude;
		snprintf(page->text, sizeof(page->text), "%.6f %c\n%.6f %c",
			 fabs(page->latitude), page->latitude < 0 ? 'S' : 'N',
			 fabs(page->longitude),
			 page->longitude < 0 ? 'W' : 'E');
	}
	if (has != page->has_position)
		ctui_map_set_markers(&page->map, &page->marker, has ? 1 : 0);
	page->has_position = has;
}

void gps_gpd_mappage_summary(const struct gps_gpd_mappage *page, char *out,
			     size_t size)
{
	if (!page->has_position)
		snprintf(out, size, "no position");
	else if (page->following)
		snprintf(out, size, "following the position");
	else
		snprintf(out, size, "not following the position");
}

int gps_gpd_mappage_width(int height)
{
	int width = 2 * (height - 3) + 2;

	return width < GPS_GPD_MAPPAGE_WIDTH_MIN ? GPS_GPD_MAPPAGE_WIDTH_MIN
						 : width;
}

/* The map inside the frame, on all but its last line, and unless it fills
 * the panel no wider than the world is: twice its height in columns, centred
 * in what is left; false when the panel is too small. */
static bool area(const struct gps_gpd_mappage *page, int y, int x, int height,
		 int width, int *ay, int *ax, int *aw, int *ah)
{
	if (height < GPS_GPD_MAPPAGE_HEIGHT_MIN ||
	    width < GPS_GPD_MAPPAGE_WIDTH_MIN)
		return false;
	*ay = y + 1;
	*ah = height - 3;
	*aw = page->filling || width - 2 < 2 * *ah ? width - 2 : 2 * *ah;
	*ax = x + 1 + (width - 2 - *aw) / 2;
	return true;
}

/* The zoom of the widest view: the whole world or, for a map that fills its
 * panel, a world as wide as the aw columns of two dots. */
static double widest(const struct gps_gpd_mappage *page, int aw)
{
	double least = page->map.view.min_zoom;

	return page->filling ? fmax(least, ctui_geo_fit_zoom(2 * aw, 2 * aw))
			     : least;
}

static bool zoomed_in(const struct gps_gpd_mappage *page, int aw)
{
	return page->map.view.zoom > widest(page, aw) + 1e-9;
}

/* Keeps the poles at the edges of the ah rows of four dots, or beyond. */
static void keep_poles_out(ctui_geo_view *view, int ah)
{
	double half = 2 * ah / ctui_geo_view_scale(view), x, y;

	ctui_geo_project(view->lon, view->lat, &x, &y);
	y = half >= 0.5 ? 0.5 : fmin(fmax(y, half), 1 - half);
	ctui_geo_unproject(x, y, &view->lon, &view->lat);
}

/* While the position is followed, a map that is zoomed in is centred on
 * it, and one that shows the whole world shows it whole. One that fills its
 * panel shows every longitude, around the latitude of the position. */
static void settle(struct gps_gpd_mappage *page, int aw, int ah)
{
	ctui_geo_view *view = &page->map.view;

	/* Moving by nothing fits the view to the area first. */
	ctui_map_pan(&page->map, aw, ah, 0, 0);
	if (!zoomed_in(page, aw))
		ctui_geo_view_set_zoom(view, widest(page, aw));
	if (page->following && page->has_position) {
		bool closer = zoomed_in(page, aw);

		view->lon = closer ? page->longitude : 0;
		view->lat = closer || page->filling
				? ctui_geo_clamp_lat(page->latitude)
				: 0;
	}
	if (page->filling)
		keep_poles_out(view, ah);
}

void gps_gpd_mappage_draw(struct gps_gpd_mappage *page, int y, int x,
			  int height, int width)
{
	char text[64];
	int ay, ax, aw, ah;

	ctui_frame_draw(y, x, height, width, false, false, "Map");
	if (!area(page, y, x, height, width, &ay, &ax, &aw, &ah))
		return;
	settle(page, aw, ah);
	ctui_map_draw(&page->map, ay, ax, aw, ah);
	gps_gpd_mappage_summary(page, text, sizeof(text));
	ctui_put(y + height - 2, x + 2, width - 4, text,
		 ctui_attr(CTUI_PAIR_MUTED, false));
}

void gps_gpd_mappage_fill(struct gps_gpd_mappage *page, bool filling,
			  int height, int width)
{
	int ay, ax, aw, ah;

	if (page->filling && !filling &&
	    area(page, 0, 0, height, width, &ay, &ax, &aw, &ah) &&
	    !zoomed_in(page, aw))
		/* The smallest world: the next area makes it fit. */
		ctui_map_reset(&page->map, 1, 1);
	page->filling = filling;
}

bool gps_gpd_mappage_hit(const struct gps_gpd_mappage *page, int y, int x,
			 int height, int width, int my, int mx)
{
	int ay, ax, aw, ah;

	return area(page, y, x, height, width, &ay, &ax, &aw, &ah) &&
	       ctui_map_hit(aw, ah, my - ay, mx - ax);
}

void gps_gpd_mappage_zoom(struct gps_gpd_mappage *page, int steps, int height,
			  int width)
{
	int ay, ax, aw, ah;

	if (!area(page, 0, 0, height, width, &ay, &ax, &aw, &ah))
		return;
	if (steps)
		ctui_map_zoom(&page->map, aw, ah, steps, -1, -1);
	else
		ctui_map_reset(&page->map, aw, ah);
	settle(page, aw, ah);
}

void gps_gpd_mappage_pan(struct gps_gpd_mappage *page, int dx, int dy,
			 int height, int width)
{
	int ay, ax, aw, ah;

	if (!area(page, 0, 0, height, width, &ay, &ax, &aw, &ah))
		return;
	settle(page, aw, ah);
	page->following = false;
	/* An eighth of the map at a time, two cells at least. */
	ctui_map_pan(&page->map, aw, ah, dx * (aw >= 16 ? aw / 8 : 2),
		     dy * (ah >= 16 ? ah / 8 : 2));
}

void gps_gpd_mappage_follow(struct gps_gpd_mappage *page, bool following)
{
	page->following = following;
}

void gps_gpd_mappage_press(struct gps_gpd_mappage *page, int y, int x,
			   int height, int width, int my, int mx)
{
	int ay, ax, aw, ah;

	if (!area(page, y, x, height, width, &ay, &ax, &aw, &ah))
		return;
	if (ctui_map_press(&page->map, aw, ah, my - ay, mx - ax))
		ctui_map_release(&page->map);
}

void gps_gpd_mappage_wheel(struct gps_gpd_mappage *page, int y, int x,
			   int height, int width, int my, int mx, int steps)
{
	int ay, ax, aw, ah;

	if (!area(page, y, x, height, width, &ay, &ax, &aw, &ah))
		return;
	settle(page, aw, ah);
	if (page->following && page->has_position)
		ctui_map_zoom(&page->map, aw, ah, steps, -1, -1);
	else
		ctui_map_wheel(&page->map, aw, ah, my - ay, mx - ax, steps);
	settle(page, aw, ah);
}
