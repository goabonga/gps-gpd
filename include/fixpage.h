/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_FIXPAGE_H
#define GPS_GPD_FIXPAGE_H

#include "snapshot.h"

#include <stdbool.h>
#include <stddef.h>

/* The most lines a snapshot is told in. */
#define GPS_GPD_FIXPAGE_LINES 11

/* One thing a snapshot says: "Latitude", "48.117300 N". */
struct gps_gpd_fixline {
	const char *label;
	char value[GPS_GPD_DEVICE_PATH + 32];
};

/*
 * What a snapshot says of the device and of the fix, one line for each
 * thing the receiver gave: the device, the fix, the latitude, the
 * longitude, the altitude, the speed, the course, the time, the satellites,
 * those received and the precision. Returns the number of lines.
 */
size_t gps_gpd_fixpage_lines(const struct gps_gpd_snapshot *snapshot,
			     struct gps_gpd_fixline *lines);

/*
 * Why a snapshot has no position: no receiver, a device that cannot be
 * opened (failure is then set), one that is listened to, a receiver without
 * a fix. Returns false, out empty, when it has one.
 */
bool gps_gpd_fixpage_status(const struct gps_gpd_snapshot *snapshot, char *out,
			    size_t size, bool *failure);

/* A word for the state bar: "no receiver", "searching", "no fix", "3D fix". */
const char *gps_gpd_fixpage_state(const struct gps_gpd_snapshot *snapshot);

/* Draws the status and the lines in height rows and width columns at
 * (y, x). */
void gps_gpd_fixpage_draw(const struct gps_gpd_snapshot *snapshot, int y, int x,
			  int height, int width);

#endif /* GPS_GPD_FIXPAGE_H */
