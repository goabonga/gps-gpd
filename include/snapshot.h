/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_SNAPSHOT_H
#define GPS_GPD_SNAPSHOT_H

#include "fix.h"
#include "wire.h"

#include <stdbool.h>
#include <stddef.h>

/* The tags of the sections of a snapshot. */
enum gps_gpd_section {
	GPS_GPD_SECTION_TIME = 1,
	GPS_GPD_SECTION_DEVICE = 2,
	GPS_GPD_SECTION_FIX = 3,
};

/* Where gps-daemon is with the device of a receiver. */
enum gps_gpd_device_state {
	/* No receiver: none is plugged in, or none could be opened. */
	GPS_GPD_DEVICE_NONE = 0,
	/* A device is being listened to, at a rate, for sentences. */
	GPS_GPD_DEVICE_PROBING = 1,
	/* A receiver is read. */
	GPS_GPD_DEVICE_READING = 2,
};

#define GPS_GPD_DEVICE_PATH 256

struct gps_gpd_device {
	uint32_t state; /* enum gps_gpd_device_state */
	uint32_t baud;	/* the rate of the line, in bits per second */
	/* Without a receiver: 0, or the errno value that kept the device at
	 * path from being opened. */
	int error;
	char path[GPS_GPD_DEVICE_PATH]; /* empty when there is no device */
};

/* What gps-daemon knew at one moment. */
struct gps_gpd_snapshot {
	/* Seconds since the epoch at which the daemon said so. */
	double time;
	struct gps_gpd_device device;
	struct gps_gpd_fix fix;
	/* Whether the daemon sent the sections. */
	bool has_device, has_fix;
};

/* Appends the sections of snapshot to w. */
void gps_gpd_snapshot_encode(struct gps_gpd_wire *w,
			     const struct gps_gpd_snapshot *snapshot);

/*
 * Reads the sections of a payload, skipping the tags it does not know. The
 * result is empty when this returns false (a damaged payload, or a fix that
 * cannot be one).
 */
bool gps_gpd_snapshot_decode(struct gps_gpd_snapshot *snapshot,
			     const void *data, size_t size);

#endif /* GPS_GPD_SNAPSHOT_H */
