/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_OPTIONS_H
#define GPS_GPD_OPTIONS_H

#include <stdbool.h>

/*
 * Reads an interval in seconds, from 0.1 to 3600, as the --interval option
 * of gps takes it. Returns false for anything else.
 */
bool gps_gpd_parse_interval(const char *text, double *seconds);

#endif /* GPS_GPD_OPTIONS_H */
