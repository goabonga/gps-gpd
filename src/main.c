/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "gps-gpd.h"

#include <stdio.h>

int main(int argc, char **argv)
{
	return gps_gpd_cli(argc, argv, stdout, stderr);
}
