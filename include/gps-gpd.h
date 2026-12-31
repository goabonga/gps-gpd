/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_H
#define GPS_GPD_H

#include <stdio.h>

#define GPS_GPD_VERSION "0.0.0"

/* Handles the command line; returns the exit status. */
int gps_gpd_cli(int argc, char **argv, FILE *out, FILE *err);

#endif /* GPS_GPD_H */
