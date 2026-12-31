/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "fixture.h"
#include "options.h"

static void test_interval(void)
{
	double seconds = 0;

	CHECK(gps_gpd_parse_interval("1", &seconds) && seconds == 1);
	CHECK(gps_gpd_parse_interval("0.5", &seconds) && seconds == 0.5);
	CHECK(gps_gpd_parse_interval("0.1", &seconds) && seconds == 0.1);
	CHECK(gps_gpd_parse_interval("3600", &seconds) && seconds == 3600);

	seconds = 7;
	CHECK(!gps_gpd_parse_interval("0.09", &seconds));
	CHECK(!gps_gpd_parse_interval("3601", &seconds));
	CHECK(!gps_gpd_parse_interval("", &seconds));
	CHECK(!gps_gpd_parse_interval("fast", &seconds));
	CHECK(!gps_gpd_parse_interval("1s", &seconds));
	CHECK(!gps_gpd_parse_interval("nan", &seconds));
	CHECK(!gps_gpd_parse_interval("inf", &seconds));
	/* A refused interval leaves the value alone. */
	CHECK(seconds == 7);
}

int main(void)
{
	test_interval();
	if (failures)
		return 1;
	puts("options tests passed");
	return 0;
}
