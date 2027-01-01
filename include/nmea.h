/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_NMEA_H
#define GPS_GPD_NMEA_H

#include "fix.h"

#include <stdbool.h>
#include <stddef.h>

/* The longest sentence read; NMEA 0183 allows 82 characters. */
#define GPS_GPD_NMEA_MAX 128
/* The satellite systems whose satellites in view are counted apart. */
#define GPS_GPD_NMEA_TALKERS 8

/*
 * Reads the NMEA 0183 sentences of a receiver into a fix: GGA, RMC, GSA,
 * GSV, VTG and GLL, whatever their talker (GP, GN, GL, GA, GB, ...).
 */
struct gps_gpd_nmea {
	struct gps_gpd_fix fix;
	/* The satellites in view each talker last counted. */
	struct gps_gpd_nmea_view {
		char id[2];
		/* The signal it was first told for, of those a satellite
		 * sends: the others tell the same satellites again. */
		char band;
		uint32_t count;
		/* The sentence awaited, and what those before it told. */
		uint32_t next, heard, best;
		/* What its last whole group of sentences told. */
		bool told;
		uint32_t received, signal;
	} view[GPS_GPD_NMEA_TALKERS];
	size_t talkers;
};

void gps_gpd_nmea_init(struct gps_gpd_nmea *nmea);

/*
 * Whether line is a whole sentence: "$", its fields, "*" and the two
 * hexadecimal digits of the checksum of the fields, with or without the end
 * of line.
 */
bool gps_gpd_nmea_valid(const char *line);

/*
 * Reads one sentence into the fix. Returns false, the fix left alone, for a
 * line that is no whole sentence; true otherwise, also for the sentences
 * that say nothing of a fix.
 */
bool gps_gpd_nmea_feed(struct gps_gpd_nmea *nmea, const char *line);

#endif /* GPS_GPD_NMEA_H */
