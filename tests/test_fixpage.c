/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "fixpage.h"
#include "fixture.h"

#include <errno.h>

/* A receiver that gives everything. */
static struct gps_gpd_snapshot reading(void)
{
	struct gps_gpd_snapshot s = {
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
		    .quality = GPS_GPD_QUALITY_GPS,
		    .mode = GPS_GPD_MODE_3D,
		    .used = 8,
		    .view = 12,
		    .received = 10,
		    .signal = 44,
		    .latitude = 48.1173,
		    .longitude = -11.5,
		    .altitude = 545.44,
		    .speed = 10,
		    .course = 84.4,
		    .time = 764426119.7,
		    .hdop = 0.9,
		    .vdop = 1.44,
		    .pdop = 1.7},
	};

	return s;
}

/* The value of the line with a label, NULL when there is none. */
static const char *value(const struct gps_gpd_snapshot *s, const char *label)
{
	static struct gps_gpd_fixline lines[GPS_GPD_FIXPAGE_LINES];
	size_t count = gps_gpd_fixpage_lines(s, lines);

	CHECK(count <= GPS_GPD_FIXPAGE_LINES);
	for (size_t i = 0; i < count; i++)
		if (!strcmp(lines[i].label, label))
			return lines[i].value;
	return NULL;
}

static bool is(const struct gps_gpd_snapshot *s, const char *label,
	       const char *expected)
{
	const char *got = value(s, label);

	if (got && expected && strcmp(got, expected) != 0)
		fprintf(stderr, "%s: %s\n", label, got);
	return got && expected ? !strcmp(got, expected) : got == expected;
}

static void test_everything(void)
{
	struct gps_gpd_snapshot s = reading();
	struct gps_gpd_fixline lines[GPS_GPD_FIXPAGE_LINES];
	char status[400] = "x";
	bool failure = true;

	CHECK(gps_gpd_fixpage_lines(&s, lines) == GPS_GPD_FIXPAGE_LINES);
	CHECK(strcmp(lines[0].label, "Device") == 0);
	CHECK(is(&s, "Device", "/dev/ttyUSB0, 9600 baud"));
	CHECK(is(&s, "Fix", "3D, GPS"));
	CHECK(is(&s, "Latitude", "48.117300 N"));
	CHECK(is(&s, "Longitude", "11.500000 W"));
	CHECK(is(&s, "Altitude", "545.4 m"));
	CHECK(is(&s, "Speed", "36.0 km/h"));
	CHECK(is(&s, "Course", "84.4 deg (E)"));
	CHECK(is(&s, "Time", "1994-03-23 12:35:19 UTC"));
	CHECK(is(&s, "Satellites", "8 used, 12 in view"));
	CHECK(is(&s, "Received", "10, up to 44 dB-Hz"));
	CHECK(is(&s, "Precision", "HDOP 0.9, VDOP 1.4, PDOP 1.7"));
	/* With a position there is nothing to explain. */
	CHECK(!gps_gpd_fixpage_status(&s, status, sizeof(status), &failure));
	CHECK(status[0] == '\0' && !failure);
	CHECK(strcmp(gps_gpd_fixpage_state(&s), "3D fix") == 0);
}

static void test_what_the_receiver_gives(void)
{
	struct gps_gpd_snapshot s = reading();

	/* South and east; a fix in two dimensions, of another quality. */
	s.fix.latitude = -33.86;
	s.fix.longitude = 151.2094;
	s.fix.mode = GPS_GPD_MODE_2D;
	s.fix.quality = GPS_GPD_QUALITY_DGPS;
	CHECK(is(&s, "Latitude", "33.860000 S"));
	CHECK(is(&s, "Longitude", "151.209400 E"));
	CHECK(is(&s, "Fix", "2D, differential GPS"));
	CHECK(strcmp(gps_gpd_fixpage_state(&s), "2D fix") == 0);
	/* Less of it: the lines go with what is not given. */
	s.fix.has = GPS_GPD_FIX_POSITION | GPS_GPD_FIX_QUALITY |
		    GPS_GPD_FIX_VIEW | GPS_GPD_FIX_VDOP;
	CHECK(is(&s, "Fix", "differential GPS"));
	CHECK(is(&s, "Altitude", NULL) && is(&s, "Speed", NULL));
	CHECK(is(&s, "Course", NULL) && is(&s, "Time", NULL));
	CHECK(is(&s, "Satellites", "12 in view"));
	CHECK(is(&s, "Received", NULL));
	CHECK(is(&s, "Precision", "VDOP 1.4"));
	CHECK(strcmp(gps_gpd_fixpage_state(&s), "fix") == 0);
	s.fix.has = GPS_GPD_FIX_POSITION | GPS_GPD_FIX_MODE | GPS_GPD_FIX_USED;
	CHECK(is(&s, "Fix", "2D"));
	CHECK(is(&s, "Satellites", "8 used"));
	CHECK(is(&s, "Precision", NULL));
	s.fix.has = GPS_GPD_FIX_POSITION;
	CHECK(is(&s, "Fix", "yes"));
	CHECK(is(&s, "Satellites", NULL));
	/* A quality this program has no name for. */
	s.fix.has = GPS_GPD_FIX_POSITION | GPS_GPD_FIX_QUALITY;
	s.fix.quality = 42;
	CHECK(is(&s, "Fix", "yes"));
}

static void test_courses(void)
{
	static const struct {
		double course;
		const char *text;
	} cases[] = {
	    {0, "0.0 deg (N)"},	      {22.4, "22.4 deg (N)"},
	    {22.5, "22.5 deg (NE)"},  {90, "90.0 deg (E)"},
	    {135, "135.0 deg (SE)"},  {180, "180.0 deg (S)"},
	    {225, "225.0 deg (SW)"},  {270, "270.0 deg (W)"},
	    {315, "315.0 deg (NW)"},  {337.5, "337.5 deg (N)"},
	    {359.9, "359.9 deg (N)"}, {360, "360.0 deg (N)"},
	    {-90, "-90.0 deg (W)"},
	};
	struct gps_gpd_snapshot s = reading();

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		s.fix.course = cases[i].course;
		CHECK(is(&s, "Course", cases[i].text));
	}
}

static bool says(const struct gps_gpd_snapshot *s, const char *expected,
		 bool failed)
{
	char status[400];
	bool failure = !failed;

	if (!gps_gpd_fixpage_status(s, status, sizeof(status), &failure))
		return false;
	if (strcmp(status, expected) != 0)
		fprintf(stderr, "status: %s\n", status);
	return !strcmp(status, expected) && failure == failed;
}

static void test_without_a_position(void)
{
	struct gps_gpd_snapshot s = reading();
	struct gps_gpd_fixline lines[GPS_GPD_FIXPAGE_LINES];

	/* A receiver without a fix: what it gives all the same. */
	s.fix.has = GPS_GPD_FIX_QUALITY | GPS_GPD_FIX_USED | GPS_GPD_FIX_VIEW |
		    GPS_GPD_FIX_TIME | GPS_GPD_FIX_RECEIVED;
	s.fix.quality = GPS_GPD_QUALITY_NONE;
	s.fix.used = 0;
	s.fix.received = 0;
	s.fix.signal = 0;
	CHECK(says(&s, "/dev/ttyUSB0 has no fix yet.", false));
	CHECK(is(&s, "Fix", "none"));
	CHECK(is(&s, "Latitude", NULL) && is(&s, "Longitude", NULL));
	CHECK(is(&s, "Satellites", "0 used, 12 in view"));
	CHECK(is(&s, "Received", "none"));
	CHECK(is(&s, "Time", "1994-03-23 12:35:19 UTC"));
	CHECK(strcmp(gps_gpd_fixpage_state(&s), "no fix") == 0);

	/* A device that is listened to. */
	s = reading();
	s.device.state = GPS_GPD_DEVICE_PROBING;
	s.device.baud = 4800;
	s.has_fix = false;
	CHECK(says(&s,
		   "Listening to /dev/ttyUSB0 at 4800 baud for a GPS "
		   "receiver.",
		   false));
	CHECK(gps_gpd_fixpage_lines(&s, lines) == 1);
	CHECK(is(&s, "Device", "/dev/ttyUSB0, 4800 baud"));
	CHECK(strcmp(gps_gpd_fixpage_state(&s), "searching") == 0);

	/* No device, and one that cannot be opened. */
	memset(&s, 0, sizeof(s));
	s.has_device = true;
	CHECK(
	    says(&s, "No GPS receiver: gps-daemon is looking for one.", false));
	CHECK(gps_gpd_fixpage_lines(&s, lines) == 0);
	CHECK(strcmp(gps_gpd_fixpage_state(&s), "no receiver") == 0);
	s.device.error = EACCES;
	snprintf(s.device.path, sizeof(s.device.path), "/dev/ttyACM0");
	{
		char expected[200];

		snprintf(expected, sizeof(expected),
			 "gps-daemon cannot open /dev/ttyACM0: %s.",
			 strerror(EACCES));
		CHECK(says(&s, expected, true));
	}
	CHECK(gps_gpd_fixpage_lines(&s, lines) == 0);
	CHECK(strcmp(gps_gpd_fixpage_state(&s), "no receiver") == 0);

	/* A daemon that says nothing of a device. */
	memset(&s, 0, sizeof(s));
	CHECK(says(&s, "gps-daemon says nothing of a receiver.", false));
	CHECK(gps_gpd_fixpage_lines(&s, lines) == 0);
	CHECK(strcmp(gps_gpd_fixpage_state(&s), "no receiver") == 0);
	/* A fix without the device it would come from is not told. */
	s = reading();
	s.has_device = false;
	CHECK(gps_gpd_fixpage_lines(&s, lines) == 0);
}

static void test_the_longest_path(void)
{
	struct gps_gpd_snapshot s = reading();
	char status[64];
	bool failure;

	memset(s.device.path, 'p', sizeof(s.device.path) - 1);
	s.device.path[0] = '/';
	CHECK(strlen(value(&s, "Device")) ==
	      sizeof(s.device.path) - 1 + strlen(", 9600 baud"));
	/* A status that does not fit is cut, not written past its end. */
	s.fix.has = 0;
	CHECK(gps_gpd_fixpage_status(&s, status, sizeof(status), &failure));
	CHECK(strlen(status) == sizeof(status) - 1);
}

int main(void)
{
	test_everything();
	test_what_the_receiver_gives();
	test_courses();
	test_without_a_position();
	test_the_longest_path();
	if (failures)
		return 1;
	puts("fixpage tests passed");
	return 0;
}
