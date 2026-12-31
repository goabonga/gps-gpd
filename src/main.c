/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "gps-gpd.h"

#include <stdio.h>

int main(int argc, char **argv)
{
	gps_gpd_options options;
	int status = gps_gpd_cli(argc, argv, stdout, stderr, &options);

	return status < 0 ? gps_gpd_run(&options) : status;
}
