/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "options.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>

#define MIN_INTERVAL 0.1
#define MAX_INTERVAL 3600

bool gps_gpd_parse_interval(const char *text, double *seconds)
{
	char *end;
	double value;

	errno = 0;
	value = strtod(text, &end);
	if (errno || end == text || *end || !isfinite(value) ||
	    value < MIN_INTERVAL || value > MAX_INTERVAL)
		return false;
	*seconds = value;
	return true;
}
