/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "fixture.h"
#include "mappage.h"

#include <curses.h>

#define NEAR(a, b) (fabs((a) - (b)) < 1e-6)

/* A panel of 22 rows and 40 columns at (1, 0): the map is 38 columns by 19
 * rows at (2, 1). */
enum { Y = 1, X = 0, HEIGHT = 22, WIDTH = 40 };

/* What a receiver in Paris, or one without a fix, makes the daemon say. */
static struct gps_gpd_snapshot at(double latitude, double longitude)
{
	struct gps_gpd_snapshot s = {
	    .has_device = true,
	    .has_fix = true,
	    .device = {.state = GPS_GPD_DEVICE_READING, .baud = 9600},
	    .fix = {.has = GPS_GPD_FIX_POSITION,
		    .latitude = latitude,
		    .longitude = longitude}};

	return s;
}

static bool summary_is(const struct gps_gpd_mappage *page, const char *text)
{
	char got[64];

	gps_gpd_mappage_summary(page, got, sizeof(got));
	return !strcmp(got, text);
}

static void test_update(void)
{
	struct gps_gpd_snapshot paris = at(48.8566, 2.3522), s;
	struct gps_gpd_mappage page;

	gps_gpd_mappage_init(&page);
	CHECK(page.following && !page.has_position);
	CHECK(page.map.marker_count == 0);
	CHECK(summary_is(&page, "no position"));
	gps_gpd_mappage_update(&page, &paris);
	CHECK(page.has_position && page.map.marker_count == 1);
	CHECK(NEAR(page.map.markers[0].lat, 48.8566));
	CHECK(NEAR(page.map.markers[0].lon, 2.3522));
	CHECK(!strcmp(page.map.markers[0].title, "Position"));
	CHECK(!strcmp(page.map.markers[0].text, "48.856600 N\n2.352200 E"));
	CHECK(summary_is(&page, "following the position"));
	/* South and west. */
	s = at(-33.86, -70.67);
	gps_gpd_mappage_update(&page, &s);
	CHECK(!strcmp(page.map.markers[0].text, "33.860000 S\n70.670000 W"));
	/* Without a position there is no marker: a receiver without a fix,
	 * a device that is listened to, no device, no word of one. */
	s = paris;
	s.fix.has = GPS_GPD_FIX_TIME;
	gps_gpd_mappage_update(&page, &s);
	CHECK(!page.has_position && page.map.marker_count == 0);
	CHECK(summary_is(&page, "no position"));
	gps_gpd_mappage_update(&page, &paris);
	CHECK(page.map.marker_count == 1);
	s = paris;
	s.device.state = GPS_GPD_DEVICE_PROBING;
	gps_gpd_mappage_update(&page, &s);
	CHECK(page.map.marker_count == 0);
	s = paris;
	s.has_fix = false;
	gps_gpd_mappage_update(&page, &s);
	CHECK(page.map.marker_count == 0);
	s = paris;
	s.has_device = false;
	gps_gpd_mappage_update(&page, &s);
	CHECK(page.map.marker_count == 0);
	gps_gpd_mappage_free(&page);
}

static void test_bubble(void)
{
	struct gps_gpd_snapshot s = at(48.8566, 2.3522);
	struct gps_gpd_mappage page;
	int my = -1, mx = -1;

	gps_gpd_mappage_init(&page);
	gps_gpd_mappage_update(&page, &s);
	/* The cell of the marker, wherever the map draws it. */
	for (int y = 0; y < HEIGHT - 3 && my < 0; y++)
		for (int x = 0; x < WIDTH - 2 && my < 0; x++)
			if (ctui_map_marker_at(&page.map, WIDTH - 2, HEIGHT - 3,
					       y, x) == 0) {
				my = Y + 1 + y;
				mx = X + 1 + x;
			}
	CHECK(my >= 0);
	/* A click on the marker tells the position, one elsewhere hides it. */
	gps_gpd_mappage_press(&page, Y, X, HEIGHT, WIDTH, my, mx);
	CHECK(page.map.marker == 0 && page.map.bubble);
	gps_gpd_mappage_press(&page, Y, X, HEIGHT, WIDTH, Y + HEIGHT - 4,
			      X + 1);
	CHECK(!page.map.bubble);
	gps_gpd_mappage_press(&page, Y, X, HEIGHT, WIDTH, my, mx);
	CHECK(page.map.bubble);
	/* The receiver moves: the bubble stays, with the new position. */
	s.fix.latitude += 0.001;
	gps_gpd_mappage_update(&page, &s);
	CHECK(page.map.marker == 0 && page.map.bubble);
	CHECK(!strcmp(page.text, "48.857600 N\n2.352200 E"));
	/* The fix is lost: the bubble goes with the marker. */
	s.fix.has = 0;
	gps_gpd_mappage_update(&page, &s);
	CHECK(page.map.marker == -1 && !page.map.bubble);
	/* A click outside the map, or on a panel too small, does nothing. */
	gps_gpd_mappage_press(&page, Y, X, HEIGHT, WIDTH, Y, X);
	gps_gpd_mappage_press(&page, Y, X, 5, WIDTH, my, mx);
	CHECK(!page.map.bubble);
	gps_gpd_mappage_free(&page);
}

static void test_zoom_follows_the_position(void)
{
	struct gps_gpd_snapshot s = at(48.8566, 2.3522);
	struct gps_gpd_mappage page;
	double world, closer;

	gps_gpd_mappage_init(&page);
	gps_gpd_mappage_update(&page, &s);
	gps_gpd_mappage_zoom(&page, 0, HEIGHT, WIDTH);
	world = page.map.view.zoom;
	/* The whole world is shown whole, not centred on the position. */
	CHECK(NEAR(page.map.view.lon, 0) && NEAR(page.map.view.lat, 0));
	gps_gpd_mappage_zoom(&page, 1, HEIGHT, WIDTH);
	CHECK(page.map.view.zoom > world);
	CHECK(NEAR(page.map.view.lon, 2.3522));
	CHECK(NEAR(page.map.view.lat, 48.8566));
	closer = page.map.view.zoom;
	gps_gpd_mappage_zoom(&page, 1, HEIGHT, WIDTH);
	gps_gpd_mappage_zoom(&page, -1, HEIGHT, WIDTH);
	CHECK(page.map.view.zoom == closer);
	/* The receiver moves: the next zoom is around where it is now. */
	s = at(-33.86, 151.2094);
	gps_gpd_mappage_update(&page, &s);
	gps_gpd_mappage_zoom(&page, 1, HEIGHT, WIDTH);
	CHECK(NEAR(page.map.view.lon, 151.2094));
	CHECK(NEAR(page.map.view.lat, -33.86));
	/* Back to the whole world. */
	gps_gpd_mappage_zoom(&page, 0, HEIGHT, WIDTH);
	CHECK(page.map.view.zoom == world);
	CHECK(NEAR(page.map.view.lon, 0) && NEAR(page.map.view.lat, 0));
	CHECK(page.following);
	/* A panel too small for a map has nothing to zoom. */
	gps_gpd_mappage_zoom(&page, 1, 5, WIDTH);
	CHECK(page.map.view.zoom == world);
	gps_gpd_mappage_free(&page);
}

static void test_moving_stops_following(void)
{
	struct gps_gpd_snapshot s = at(48.8566, 2.3522);
	struct gps_gpd_mappage page;
	double lon, lat;

	gps_gpd_mappage_init(&page);
	gps_gpd_mappage_update(&page, &s);
	gps_gpd_mappage_zoom(&page, 4, HEIGHT, WIDTH);
	gps_gpd_mappage_pan(&page, 1, 0, HEIGHT, WIDTH);
	CHECK(!page.following);
	CHECK(summary_is(&page, "not following the position"));
	CHECK(page.map.view.lon > 2.3522);
	CHECK(NEAR(page.map.view.lat, 48.8566));
	lon = page.map.view.lon;
	gps_gpd_mappage_pan(&page, -1, 0, HEIGHT, WIDTH);
	CHECK(NEAR(page.map.view.lon, 2.3522));
	gps_gpd_mappage_pan(&page, 0, -1, HEIGHT, WIDTH);
	CHECK(page.map.view.lat > 48.8566);
	gps_gpd_mappage_pan(&page, 0, 1, HEIGHT, WIDTH);
	gps_gpd_mappage_pan(&page, 0, 1, HEIGHT, WIDTH);
	CHECK(page.map.view.lat < 48.8566);
	CHECK(lon > page.map.view.lon);
	/* The zoom is then around where the map is, not the position. */
	lon = page.map.view.lon;
	lat = page.map.view.lat;
	gps_gpd_mappage_zoom(&page, -1, HEIGHT, WIDTH);
	CHECK(NEAR(page.map.view.lon, lon) && NEAR(page.map.view.lat, lat));
	/* Followed again, the map comes back to the position. */
	gps_gpd_mappage_follow(&page, true);
	CHECK(summary_is(&page, "following the position"));
	gps_gpd_mappage_zoom(&page, 1, HEIGHT, WIDTH);
	CHECK(NEAR(page.map.view.lon, 2.3522));
	CHECK(NEAR(page.map.view.lat, 48.8566));
	gps_gpd_mappage_follow(&page, false);
	CHECK(!page.following);
	/* A panel too small for a map does not move, nor stop following. */
	gps_gpd_mappage_follow(&page, true);
	gps_gpd_mappage_pan(&page, 1, 0, 5, WIDTH);
	CHECK(page.following);
	gps_gpd_mappage_free(&page);
}

static void test_wheel(void)
{
	struct gps_gpd_snapshot s = at(48.8566, 2.3522);
	struct gps_gpd_mappage page;
	double zoom;

	gps_gpd_mappage_init(&page);
	gps_gpd_mappage_update(&page, &s);
	gps_gpd_mappage_zoom(&page, 0, HEIGHT, WIDTH);
	zoom = page.map.view.zoom;
	/* While the position is followed the wheel zooms on it, wherever it
	 * points. */
	gps_gpd_mappage_wheel(&page, Y, X, HEIGHT, WIDTH, Y + 2, X + 2, 1);
	CHECK(page.map.view.zoom > zoom);
	CHECK(NEAR(page.map.view.lon, 2.3522));
	CHECK(NEAR(page.map.view.lat, 48.8566));
	gps_gpd_mappage_wheel(&page, Y, X, HEIGHT, WIDTH, Y + 2, X + 2, -1);
	CHECK(page.map.view.zoom == zoom);
	/* Otherwise it zooms where it points: towards the north-west here. */
	gps_gpd_mappage_follow(&page, false);
	gps_gpd_mappage_wheel(&page, Y, X, HEIGHT, WIDTH, Y + 2, X + 2, 1);
	CHECK(page.map.view.zoom > zoom);
	CHECK(page.map.view.lon < 0 && page.map.view.lat > 0);
	/* A panel too small for a map has nothing to zoom. */
	zoom = page.map.view.zoom;
	gps_gpd_mappage_wheel(&page, Y, X, 5, WIDTH, Y + 2, X + 2, 1);
	CHECK(page.map.view.zoom == zoom);
	gps_gpd_mappage_free(&page);
}

static void test_geometry(void)
{
	struct gps_gpd_mappage page = {0};

	/* As wide as the world is: twice the rows of the map, and the frame;
	 * never narrower than a panel may be. */
	CHECK(gps_gpd_mappage_width(22) == 40);
	CHECK(gps_gpd_mappage_width(12) == 20);
	CHECK(gps_gpd_mappage_width(6) == GPS_GPD_MAPPAGE_WIDTH_MIN);
	/* The map is inside the frame and no wider than the world: a panel of
	 * 12 lines at line 20 has it from line 21 to 29, and from column 31
	 * to 48 in 80 columns. */
	CHECK(gps_gpd_mappage_hit(&page, 20, 0, 12, 80, 21, 31));
	CHECK(gps_gpd_mappage_hit(&page, 20, 0, 12, 80, 29, 48));
	CHECK(!gps_gpd_mappage_hit(&page, 20, 0, 12, 80, 21, 30));
	CHECK(!gps_gpd_mappage_hit(&page, 20, 0, 12, 80, 21, 49));
	CHECK(!gps_gpd_mappage_hit(&page, 20, 0, 12, 80, 20, 31));
	CHECK(!gps_gpd_mappage_hit(&page, 20, 0, 12, 80, 30, 31));
	CHECK(!gps_gpd_mappage_hit(&page, 20, 0, 5, 80, 21, 31));
	CHECK(!gps_gpd_mappage_hit(&page, 20, 0, 12, 19, 21, 5));
}

static void test_filling(void)
{
	enum { WIDE = 122, COLUMNS = WIDE - 2, ROWS = HEIGHT - 3 };
	struct gps_gpd_snapshot s = at(48.8566, 2.3522);
	struct gps_gpd_mappage page;
	double least, half, x, y;

	gps_gpd_mappage_init(&page);
	gps_gpd_mappage_update(&page, &s);
	gps_gpd_mappage_zoom(&page, 0, HEIGHT, WIDE);
	CHECK(!gps_gpd_mappage_hit(&page, Y, X, HEIGHT, WIDE, Y + 1, X + 1));
	/* The whole panel is the map, and the world as wide as it. */
	gps_gpd_mappage_fill(&page, true, HEIGHT, WIDE);
	gps_gpd_mappage_zoom(&page, 0, HEIGHT, WIDE);
	CHECK(gps_gpd_mappage_hit(&page, Y, X, HEIGHT, WIDE, Y + 1, X + 1));
	CHECK(
	    gps_gpd_mappage_hit(&page, Y, X, HEIGHT, WIDE, Y + 1, X + COLUMNS));
	CHECK(NEAR(ctui_geo_view_scale(&page.map.view), 2 * COLUMNS));
	CHECK(NEAR(page.map.view.lon, 0));
	CHECK(NEAR(page.map.view.lat, 48.8566));
	least = page.map.view.zoom;
	gps_gpd_mappage_zoom(&page, -3, HEIGHT, WIDE);
	CHECK(NEAR(page.map.view.zoom, least));
	/* Near a pole the map stops at the edge of the world. */
	s = at(84, 2.3522);
	gps_gpd_mappage_update(&page, &s);
	gps_gpd_mappage_zoom(&page, 0, HEIGHT, WIDE);
	half = 2 * ROWS / ctui_geo_view_scale(&page.map.view);
	ctui_geo_project(page.map.view.lon, page.map.view.lat, &x, &y);
	CHECK(NEAR(y, half));
	/* Zoomed in, it is centred on the position, and stays as close once
	 * it stops filling. */
	s = at(48.8566, 2.3522);
	gps_gpd_mappage_update(&page, &s);
	gps_gpd_mappage_zoom(&page, 2, HEIGHT, WIDE);
	CHECK(NEAR(page.map.view.lon, 2.3522));
	gps_gpd_mappage_fill(&page, false, HEIGHT, WIDE);
	gps_gpd_mappage_zoom(&page, 1, HEIGHT, WIDTH);
	CHECK(NEAR(page.map.view.zoom, least + 3 * CTUI_MAP_ZOOM_STEP));
	/* From its widest view, it is the whole world again. */
	gps_gpd_mappage_fill(&page, true, HEIGHT, WIDTH);
	gps_gpd_mappage_zoom(&page, 0, HEIGHT, WIDE);
	gps_gpd_mappage_fill(&page, false, HEIGHT, WIDE);
	gps_gpd_mappage_wheel(&page, Y, X, HEIGHT, WIDTH, Y + 2, X + 2, 0);
	CHECK(NEAR(page.map.view.zoom, page.map.view.min_zoom));
	CHECK(NEAR(page.map.view.lat, 0) && NEAR(page.map.view.lon, 0));
	gps_gpd_mappage_free(&page);
}

int main(void)
{
	test_update();
	test_bubble();
	test_zoom_follows_the_position();
	test_moving_stops_following();
	test_wheel();
	test_geometry();
	test_filling();
	if (failures)
		return 1;
	puts("map page tests passed");
	return 0;
}
