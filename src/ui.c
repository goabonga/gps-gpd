/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "client.h"
#include "config.h"
#include "fixpage.h"
#include "gps-gpd.h"
#include "help.h"
#include "mappage.h"

#include <ctui/statusbar.h>
#include <ctui/tabbar.h>
#include <ctui/text.h>
#include <ctui/theme.h>
#include <curses.h>
#include <errno.h>
#include <locale.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* How long getch() waits before the loop looks at the clock again. */
#define TICK_MS 100
/* The least columns of the terminal for the fix to stand beside the map,
 * and the columns it is given there at least. */
#define BESIDE_MIN 72
#define FIX_COLUMNS 38
/* The rows of the fix above the map on a narrower terminal. */
#define FIX_ROWS 13

#define BRAND_UNICODE "\xef\x81\x9b" /* crosshairs (Nerd Fonts) */
#define BRAND_ASCII "(+)"

static volatile sig_atomic_t quit;

static void on_signal(int number)
{
	(void)number;
	quit = 1;
}

static double now_seconds(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

typedef struct app {
	const gps_gpd_config *config;
	const gps_gpd_options *options;
	gps_gpd_help help;
	/* What the daemon last said. */
	struct gps_gpd_snapshot snapshot;
	bool have_snapshot;
	/* 0, or the errno value of the last request the daemon did not
	 * answer; when it was sent, on the monotonic clock. */
	int error;
	double fetched;
	/* Where the receiver is. */
	struct gps_gpd_mappage map;
	bool fullscreen; /* the map alone, where it has the room */
} app;

/* Asks the daemon for a snapshot; on failure the last one stays shown. */
static void fetch(app *a)
{
	struct gps_gpd_snapshot snapshot;

	a->fetched = now_seconds();
	a->error = gps_gpd_client_fetch(a->options->socket, &snapshot);
	if (a->error)
		return;
	a->snapshot = snapshot;
	a->have_snapshot = true;
	gps_gpd_mappage_update(&a->map, &snapshot);
}

/* The brand on green and its divider into the bar. */
static void draw_brand(const char *icon)
{
	const ctui_palette *palette = ctui_theme_palette();
	char text[32];

	snprintf(text, sizeof(text), " %s ", icon);
	int x = ctui_put(0, 0, COLS, text,
			 ctui_attr_color(palette->dark, palette->green));
	ctui_put(0, x, COLS - x, ctui_theme_glyphs()->hard_right,
		 ctui_attr_color(palette->green,
				 ctui_tone_background(CTUI_TONE_BAR)));
}

/* The rows between the bars. */
static int body_rows(void)
{
	return LINES > 2 ? LINES - 2 : 0;
}

/* Why the daemon is not asked anything, and what to do about it. */
static void draw_no_daemon(const app *a)
{
	char line[4200];

	snprintf(line, sizeof(line), "gps-daemon does not answer on %s: %s.",
		 a->options->socket, strerror(a->error));
	ctui_put(2, 2, COLS - 4, line, ctui_attr(CTUI_PAIR_ERROR, false));
	if (body_rows() < 3)
		return;
	if (a->error == EACCES)
		ctui_put(3, 2, COLS - 4,
			 "The socket is for the members of the group gps-gpd.",
			 ctui_attr(CTUI_PAIR_MUTED, false));
	else if (a->error == ENOENT || a->error == ECONNREFUSED)
		ctui_put(3, 2, COLS - 4,
			 "Is it running? Start it with: systemctl start "
			 "gps-daemon.service",
			 ctui_attr(CTUI_PAIR_MUTED, false));
}

/*
 * How the body is shared: the map and, beside it or on a narrow terminal
 * above it, the fix; or the map alone. What has no room has no height.
 */
struct split {
	int fix_y, fix_x, fix_height, fix_width;
	int map_y, map_x, map_height, map_width;
};

static struct split split_body(const app *a)
{
	int rows = body_rows();
	struct split split = {.fix_y = 2,
			      .fix_x = 2,
			      .fix_height = rows - 1,
			      .fix_width = COLS - 4};

	if (a->fullscreen && rows >= GPS_GPD_MAPPAGE_HEIGHT_MIN &&
	    COLS >= GPS_GPD_MAPPAGE_WIDTH_MIN) {
		split.fix_height = 0;
		split.map_y = 1;
		split.map_height = rows;
		split.map_width = COLS;
	} else if (COLS >= BESIDE_MIN && rows >= GPS_GPD_MAPPAGE_HEIGHT_MIN) {
		/* As wide as the world is, unless the fix needs the room. */
		int width = gps_gpd_mappage_width(rows);
		int most = COLS - FIX_COLUMNS;

		split.map_y = 1;
		split.map_height = rows;
		split.map_width = width < most ? width : most;
		split.fix_x = split.map_width + 2;
		split.fix_width = COLS - split.fix_x - 2;
	} else if (COLS < BESIDE_MIN &&
		   rows - FIX_ROWS >= GPS_GPD_MAPPAGE_HEIGHT_MIN &&
		   COLS >= GPS_GPD_MAPPAGE_WIDTH_MIN) {
		split.fix_height = FIX_ROWS - 1;
		split.map_y = 1 + FIX_ROWS;
		split.map_height = rows - FIX_ROWS;
		split.map_width = COLS;
	}
	return split;
}

/* Whether the map and the fix are what the body shows. */
static bool fix_shown(const app *a)
{
	return a->have_snapshot && body_rows() >= 2;
}

static void draw_body(app *a)
{
	struct split split = split_body(a);

	if (body_rows() < 2)
		return;
	if (!a->have_snapshot) {
		if (a->error)
			draw_no_daemon(a);
		return;
	}
	gps_gpd_fixpage_draw(&a->snapshot, split.fix_y, split.fix_x,
			     split.fix_height, split.fix_width);
	if (split.map_height)
		gps_gpd_mappage_draw(&a->map, split.map_y, split.map_x,
				     split.map_height, split.map_width);
}

static void draw(app *a)
{
	bool unicode = ctui_theme_unicode();
	/* The trailing space keeps the cell of the divider. */
	ctui_tabbar bar = {.brand =
			       unicode ? BRAND_UNICODE " " : BRAND_ASCII " "};
	char state[160];
	ctui_segment left[2] = {{"gps-gpd", CTUI_TONE_DARK, true}};
	size_t count = 1;
	const ctui_segment right[] = {{GPS_GPD_VERSION, CTUI_TONE_DARK, false}};

	if (a->error && a->have_snapshot) {
		/* The body shows what the daemon last said. */
		snprintf(state, sizeof(state), "gps-daemon: %s",
			 strerror(a->error));
		left[count++] = (ctui_segment){state, CTUI_TONE_BAD, false};
	} else if (a->have_snapshot) {
		left[count++] = (ctui_segment){
		    gps_gpd_fixpage_state(&a->snapshot), CTUI_TONE_IDLE, false};
	}
	ctui_style_begin(&a->config->style);
	erase();
	if (LINES > 0) {
		ctui_tabbar_draw(0, &bar);
		draw_brand(unicode ? BRAND_UNICODE : BRAND_ASCII);
	}
	draw_body(a);
	if (LINES > 1)
		ctui_statusbar_draw(LINES - 1, left, count, right, 1);
	gps_gpd_help_draw(&a->help);
	ctui_style_end();
	refresh();
}

/* A left press or a turn of the wheel on the map. */
static void body_mouse(app *a, const MEVENT *event)
{
	struct split split = split_body(a);
	int wheel = event->bstate & BUTTON4_PRESSED   ? 1
		    : event->bstate & BUTTON5_PRESSED ? -1
						      : 0;

	if (!fix_shown(a) || !split.map_height ||
	    !gps_gpd_mappage_hit(&a->map, split.map_y, split.map_x,
				 split.map_height, split.map_width, event->y,
				 event->x))
		return;
	if (wheel)
		gps_gpd_mappage_wheel(&a->map, split.map_y, split.map_x,
				      split.map_height, split.map_width,
				      event->y, event->x, wheel);
	else if (event->bstate & (BUTTON1_PRESSED | BUTTON1_CLICKED))
		gps_gpd_mappage_press(&a->map, split.map_y, split.map_x,
				      split.map_height, split.map_width,
				      event->y, event->x);
}

static void mouse(app *a)
{
	MEVENT event;

	/* One KEY_MOUSE can stand for several queued events. */
	while (getmouse(&event) == OK) {
		if (a->help.open)
			gps_gpd_help_mouse(&a->help, event.y, event.x,
					   event.bstate, LINES, COLS);
		else
			body_mouse(a, &event);
	}
}

/* What an action does to the map; false for the other actions. */
static bool map_action(app *a, gps_gpd_action action)
{
	struct split split = split_body(a);
	int height = split.map_height, width = split.map_width;

	switch (action) {
	case GPS_GPD_ACT_ZOOM_IN:
		gps_gpd_mappage_zoom(&a->map, 1, height, width);
		return true;
	case GPS_GPD_ACT_ZOOM_OUT:
		gps_gpd_mappage_zoom(&a->map, -1, height, width);
		return true;
	case GPS_GPD_ACT_ZOOM_RESET:
		gps_gpd_mappage_zoom(&a->map, 0, height, width);
		return true;
	case GPS_GPD_ACT_FOLLOW:
		gps_gpd_mappage_follow(&a->map, !a->map.following);
		return true;
	case GPS_GPD_ACT_FULLSCREEN:
		a->fullscreen = !a->fullscreen;
		gps_gpd_mappage_fill(&a->map, a->fullscreen, height, width);
		return true;
	case GPS_GPD_ACT_PAN_LEFT:
		gps_gpd_mappage_pan(&a->map, -1, 0, height, width);
		return true;
	case GPS_GPD_ACT_PAN_RIGHT:
		gps_gpd_mappage_pan(&a->map, 1, 0, height, width);
		return true;
	case GPS_GPD_ACT_PAN_UP:
		gps_gpd_mappage_pan(&a->map, 0, -1, height, width);
		return true;
	case GPS_GPD_ACT_PAN_DOWN:
		gps_gpd_mappage_pan(&a->map, 0, 1, height, width);
		return true;
	default:
		return false;
	}
}

static void key(app *a, int key)
{
	gps_gpd_action action = gps_gpd_config_action(a->config, key);

	if (a->help.open)
		gps_gpd_help_key(&a->help, key, LINES, COLS);
	else if (action == GPS_GPD_ACT_HELP)
		gps_gpd_help_open(&a->help);
	else if (action == GPS_GPD_ACT_QUIT)
		quit = 1;
	else if (fix_shown(a))
		map_action(a, action);
}

static void loop(app *a)
{
	timeout(TICK_MS);
	fetch(a);
	while (!quit) {
		if (now_seconds() - a->fetched >= a->options->interval)
			fetch(a);
		draw(a);
		int pressed = getch();
		if (pressed == KEY_RESIZE)
			clearok(stdscr, true);
		else if (pressed == KEY_MOUSE)
			mouse(a);
		else if (pressed != ERR)
			key(a, pressed);
	}
}

int gps_gpd_run(const gps_gpd_options *options)
{
	static gps_gpd_config config;
	static app a;
	char error[512];

	if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
		fputs("gps: an interactive terminal is required\n", stderr);
		return 1;
	}
	if (!gps_gpd_config_load(&config, error, sizeof(error))) {
		fprintf(stderr, "gps: %s\n", error);
		return 1;
	}
	setlocale(LC_ALL, "");
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);
	SCREEN *screen = newterm(NULL, stdout, stdin);
	if (!screen) {
		fputs("gps: cannot initialise the terminal\n", stderr);
		return 1;
	}
	bool ready =
	    raw() != ERR && noecho() != ERR && keypad(stdscr, true) != ERR;
	if (ready) {
		curs_set(0);
		set_escdelay(25);
		mouseinterval(0);
		mousemask(ALL_MOUSE_EVENTS, NULL);
		gps_gpd_config_apply(&config);
		gps_gpd_help_bind(&config);
		a.config = &config;
		a.options = options;
		gps_gpd_mappage_init(&a.map);
		loop(&a);
		gps_gpd_mappage_free(&a.map);
		gps_gpd_help_bind(NULL);
	}
	endwin();
	delscreen(screen);
	if (!ready)
		fputs("gps: cannot configure the terminal\n", stderr);
	return ready ? 0 : 1;
}
