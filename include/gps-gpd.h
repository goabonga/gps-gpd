/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_H
#define GPS_GPD_H

#include <stdio.h>

#define GPS_GPD_VERSION "0.0.0"

/*
 * Handles the command line. Returns the exit status of an option that ran,
 * or -1 when the interface must start.
 */
int gps_gpd_cli(int argc, char **argv, FILE *out, FILE *err);

/* Runs the interface; returns the exit status. */
int gps_gpd_run(void);

#endif /* GPS_GPD_H */
