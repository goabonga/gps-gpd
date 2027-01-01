/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_H
#define GPS_GPD_H

#include <stdio.h>

#define GPS_GPD_VERSION "0.2.0"

/* What the command line asks of the interface. */
typedef struct gps_gpd_options {
	const char *socket; /* where gps-daemon listens */
	double interval;    /* seconds between two snapshots */
} gps_gpd_options;

/*
 * Handles the command line. Returns the exit status of an option that ran,
 * or -1 when the interface must start, with options filled in.
 */
int gps_gpd_cli(int argc, char **argv, FILE *out, FILE *err,
		gps_gpd_options *options);

/* Runs the interface; returns the exit status. */
int gps_gpd_run(const gps_gpd_options *options);

#endif /* GPS_GPD_H */
