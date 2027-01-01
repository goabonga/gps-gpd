/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "fixture.h"
#include "snapshot.h"

#include <errno.h>

static void test_roundtrip(void)
{
	struct gps_gpd_snapshot in = {.time = 1700000000.25}, out;
	struct gps_gpd_wire w;

	gps_gpd_wire_init(&w);
	gps_gpd_snapshot_encode(&w, &in);
	CHECK(!w.failed);
	CHECK(gps_gpd_snapshot_decode(&out, w.data, w.size));
	CHECK(out.time == 1700000000.25);
	CHECK(!out.has_device && !out.has_fix);
	gps_gpd_wire_free(&w);
}

static void test_unknown_section(void)
{
	struct gps_gpd_snapshot in = {.time = 5}, out;
	struct gps_gpd_wire w;
	size_t mark;

	/* A section from a newer daemon is skipped. */
	gps_gpd_wire_init(&w);
	mark = gps_gpd_wire_begin(&w, 9999);
	gps_gpd_put_str(&w, "from the future");
	gps_gpd_wire_end(&w, mark);
	gps_gpd_snapshot_encode(&w, &in);
	CHECK(gps_gpd_snapshot_decode(&out, w.data, w.size));
	CHECK(out.time == 5);
	gps_gpd_wire_free(&w);
}

static void test_damaged(void)
{
	struct gps_gpd_snapshot in = {.time = 5}, out;
	struct gps_gpd_wire w;

	gps_gpd_wire_init(&w);
	gps_gpd_snapshot_encode(&w, &in);
	/* Cut short, in the middle of a section. */
	CHECK(!gps_gpd_snapshot_decode(&out, w.data, w.size - 1));
	/* A section too short for what it holds. */
	w.data[7] = 4;
	CHECK(!gps_gpd_snapshot_decode(&out, w.data, w.size));
	gps_gpd_wire_free(&w);

	/* An empty payload is an empty snapshot. */
	CHECK(gps_gpd_snapshot_decode(&out, "", 0));
	CHECK(out.time == 0);
}

static struct gps_gpd_snapshot reading(void)
{
	struct gps_gpd_snapshot s = {
	    .time = 1700000000.5,
	    .has_device = true,
	    .has_fix = true,
	    .device = {.state = GPS_GPD_DEVICE_READING,
		       .baud = 9600,
		       .path = "/dev/ttyUSB0"},
	    .fix = {.has = GPS_GPD_FIX_POSITION | GPS_GPD_FIX_ALTITUDE |
			   GPS_GPD_FIX_SPEED | GPS_GPD_FIX_COURSE |
			   GPS_GPD_FIX_TIME | GPS_GPD_FIX_QUALITY |
			   GPS_GPD_FIX_MODE | GPS_GPD_FIX_USED |
			   GPS_GPD_FIX_VIEW | GPS_GPD_FIX_HDOP |
			   GPS_GPD_FIX_VDOP | GPS_GPD_FIX_PDOP |
			   GPS_GPD_FIX_RECEIVED,
		    .quality = GPS_GPD_QUALITY_DGPS,
		    .mode = GPS_GPD_MODE_3D,
		    .used = 9,
		    .view = 14,
		    .received = 11,
		    .signal = 43,
		    .latitude = -33.86,
		    .longitude = 151.2094,
		    .altitude = 58.5,
		    .speed = 1.25,
		    .course = 271.5,
		    .time = 1700000001.0,
		    .hdop = 0.9,
		    .vdop = 1.4,
		    .pdop = 1.7},
	};

	return s;
}

static void test_device_and_fix(void)
{
	struct gps_gpd_snapshot in = reading(), out;
	struct gps_gpd_wire w;

	gps_gpd_wire_init(&w);
	gps_gpd_snapshot_encode(&w, &in);
	CHECK(gps_gpd_snapshot_decode(&out, w.data, w.size));
	CHECK(out.has_device && out.has_fix);
	CHECK(out.device.state == GPS_GPD_DEVICE_READING);
	CHECK(out.device.baud == 9600);
	CHECK(out.device.error == 0);
	CHECK(strcmp(out.device.path, "/dev/ttyUSB0") == 0);
	CHECK(out.fix.has == in.fix.has);
	CHECK(out.fix.quality == GPS_GPD_QUALITY_DGPS);
	CHECK(out.fix.mode == GPS_GPD_MODE_3D);
	CHECK(out.fix.used == 9 && out.fix.view == 14);
	CHECK(out.fix.received == 11 && out.fix.signal == 43);
	CHECK(out.fix.latitude == -33.86 && out.fix.longitude == 151.2094);
	CHECK(out.fix.altitude == 58.5 && out.fix.speed == 1.25);
	CHECK(out.fix.course == 271.5 && out.fix.time == 1700000001.0);
	CHECK(out.fix.hdop == 0.9 && out.fix.vdop == 1.4 &&
	      out.fix.pdop == 1.7);
	/* Cut anywhere, the payload is refused and the result empty. */
	for (size_t size = 1; size < w.size; size++) {
		if (gps_gpd_snapshot_decode(&out, w.data, size))
			/* ...unless the cut falls between two sections. */
			CHECK(!out.has_fix);
		else
			CHECK(!out.has_device && !out.has_fix && out.time == 0);
	}
	gps_gpd_wire_free(&w);
}

static void test_no_device(void)
{
	struct gps_gpd_snapshot in = {.has_device = true,
				      .device = {.error = EACCES,
						 .path = "/dev/ttyACM0"}},
				out;
	struct gps_gpd_wire w;

	gps_gpd_wire_init(&w);
	gps_gpd_snapshot_encode(&w, &in);
	CHECK(gps_gpd_snapshot_decode(&out, w.data, w.size));
	CHECK(out.has_device && !out.has_fix);
	CHECK(out.device.state == GPS_GPD_DEVICE_NONE);
	CHECK(out.device.error == EACCES);
	CHECK(strcmp(out.device.path, "/dev/ttyACM0") == 0);
	gps_gpd_wire_free(&w);
}

/* Whether a snapshot is refused once changed. */
static bool refused(const struct gps_gpd_snapshot *in)
{
	struct gps_gpd_snapshot out;
	struct gps_gpd_wire w;
	bool ok;

	gps_gpd_wire_init(&w);
	gps_gpd_snapshot_encode(&w, in);
	ok = gps_gpd_snapshot_decode(&out, w.data, w.size);
	gps_gpd_wire_free(&w);
	return !ok && !out.has_device && !out.has_fix;
}

static void test_values_that_are_none(void)
{
	struct gps_gpd_snapshot s = reading();

	CHECK(!refused(&s));
	s.device.state = 3;
	CHECK(refused(&s));
	s = reading();
	s.device.error = -1;
	CHECK(refused(&s));
	s = reading();
	s.fix.latitude = 90.5;
	CHECK(refused(&s));
	s = reading();
	s.fix.longitude = -180.5;
	CHECK(refused(&s));
	s = reading();
	s.fix.latitude = NAN;
	CHECK(refused(&s));
	s = reading();
	s.fix.speed = INFINITY;
	CHECK(refused(&s));
	s = reading();
	s.fix.hdop = -INFINITY;
	CHECK(refused(&s));
}

int main(void)
{
	test_roundtrip();
	test_unknown_section();
	test_damaged();
	test_device_and_fix();
	test_no_device();
	test_values_that_are_none();
	if (failures)
		return 1;
	puts("snapshot tests passed");
	return 0;
}
