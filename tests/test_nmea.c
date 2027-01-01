/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "fixture.h"
#include "nmea.h"

#define NEAR(a, b) (fabs((a) - (b)) < 1e-6)

/* Whether two fixes say the same. */
static bool same(const struct gps_gpd_fix *a, const struct gps_gpd_fix *b)
{
	return a->has == b->has && a->quality == b->quality &&
	       a->mode == b->mode && a->used == b->used && a->view == b->view &&
	       a->received == b->received && a->signal == b->signal &&
	       NEAR(a->latitude, b->latitude) &&
	       NEAR(a->longitude, b->longitude) &&
	       NEAR(a->altitude, b->altitude) && NEAR(a->speed, b->speed) &&
	       NEAR(a->course, b->course) && NEAR(a->time, b->time) &&
	       NEAR(a->hdop, b->hdop) && NEAR(a->vdop, b->vdop) &&
	       NEAR(a->pdop, b->pdop);
}

/* The sentence of fields, with the checksum this test computes itself. */
static const char *sentence(const char *fields)
{
	static char line[256];
	unsigned sum = 0;

	for (const char *p = fields; *p; p++)
		sum ^= (unsigned char)*p;
	snprintf(line, sizeof(line), "$%s*%02X\r\n", fields, sum);
	return line;
}

static void test_valid(void)
{
	/* Sentences as receivers write them, checksum included. */
	CHECK(gps_gpd_nmea_valid("$GPGGA,123519,4807.038,N,01131.000,E,1,08,"
				 "0.9,545.4,M,46.9,M,,*47"));
	CHECK(gps_gpd_nmea_valid("$GPRMC,123519,A,4807.038,N,01131.000,E,"
				 "022.4,084.4,230394,003.1,W*6A\r\n"));
	CHECK(gps_gpd_nmea_valid("$GPGSA,A,3,04,05,,09,12,,,24,,,,,2.5,1.3,"
				 "2.1*39\n"));
	/* The digits of the checksum may be in lower case. */
	CHECK(gps_gpd_nmea_valid("$GPRMC,123519,A,4807.038,N,01131.000,E,"
				 "022.4,084.4,230394,003.1,W*6a"));
}

static void test_invalid(void)
{
	char longest[300] = "$GPGGA,";

	CHECK(!gps_gpd_nmea_valid(""));
	CHECK(!gps_gpd_nmea_valid("\r\n"));
	CHECK(!gps_gpd_nmea_valid("GPGGA,1*00"));
	/* Another checksum than the one of the fields. */
	CHECK(!gps_gpd_nmea_valid("$GPGGA,123519,4807.038,N,01131.000,E,1,08,"
				  "0.9,545.4,M,46.9,M,,*48"));
	/* A field damaged on the line. */
	CHECK(!gps_gpd_nmea_valid("$GPGGA,123519,4807.039,N,01131.000,E,1,08,"
				  "0.9,545.4,M,46.9,M,,*47"));
	/* Truncated: before the checksum, in it, and in the fields. */
	CHECK(!gps_gpd_nmea_valid("$GPGGA,123519,4807.038,N,01131.000,E,1,08,"
				  "0.9,545.4,M,46.9,M,,"));
	CHECK(!gps_gpd_nmea_valid("$GPGGA,123519,4807.038,N,01131.000,E,1,08,"
				  "0.9,545.4,M,46.9,M,,*"));
	CHECK(!gps_gpd_nmea_valid("$GPGGA,123519,4807.038,N,01131.000,E,1,08,"
				  "0.9,545.4,M,46.9,M,,*4"));
	CHECK(!gps_gpd_nmea_valid("$GPGGA,123519,4807.03"));
	CHECK(!gps_gpd_nmea_valid("$*00"));
	/* Something after the checksum, noise among the fields. */
	CHECK(!gps_gpd_nmea_valid("$GPGGA,123519,4807.038,N,01131.000,E,1,08,"
				  "0.9,545.4,M,46.9,M,,*47$GP"));
	CHECK(!gps_gpd_nmea_valid("$GP\x01GA,1*00"));
	CHECK(!gps_gpd_nmea_valid("$GP\xffGA,1*00"));
	/* Longer than a sentence may be. */
	memset(longest + 7, '1', 200);
	CHECK(!gps_gpd_nmea_valid(sentence(longest + 1)));
}

static void test_fix(void)
{
	struct gps_gpd_nmea nmea;
	const struct gps_gpd_fix *fix = &nmea.fix;

	gps_gpd_nmea_init(&nmea);
	CHECK(fix->has == 0);
	CHECK(gps_gpd_nmea_feed(&nmea,
				"$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,"
				"545.4,M,46.9,M,,*47"));
	CHECK(fix->has ==
	      (GPS_GPD_FIX_POSITION | GPS_GPD_FIX_ALTITUDE |
	       GPS_GPD_FIX_QUALITY | GPS_GPD_FIX_USED | GPS_GPD_FIX_HDOP));
	CHECK(NEAR(fix->latitude, 48.1173));
	CHECK(NEAR(fix->longitude, 11.0 + 31.0 / 60));
	CHECK(NEAR(fix->altitude, 545.4));
	CHECK(fix->quality == GPS_GPD_QUALITY_GPS);
	CHECK(fix->used == 8);
	CHECK(NEAR(fix->hdop, 0.9));

	CHECK(gps_gpd_nmea_feed(&nmea,
				"$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,"
				"084.4,230394,003.1,W*6A\r\n"));
	CHECK(fix->has & GPS_GPD_FIX_TIME);
	/* 1994-03-23 12:35:19 UTC. */
	CHECK(NEAR(fix->time, 764426119.0));
	CHECK(fix->has & GPS_GPD_FIX_SPEED);
	CHECK(NEAR(fix->speed, 22.4 * 0.514444));
	CHECK(fix->has & GPS_GPD_FIX_COURSE);
	CHECK(NEAR(fix->course, 84.4));

	CHECK(gps_gpd_nmea_feed(
	    &nmea, "$GPGSA,A,3,04,05,,09,12,,,24,,,,,2.5,1.3,2.1*39"));
	CHECK(fix->has & GPS_GPD_FIX_MODE);
	CHECK(fix->mode == GPS_GPD_MODE_3D);
	CHECK(NEAR(fix->pdop, 2.5) && NEAR(fix->hdop, 1.3) &&
	      NEAR(fix->vdop, 2.1));
	CHECK((fix->has & (GPS_GPD_FIX_PDOP | GPS_GPD_FIX_VDOP)) ==
	      (GPS_GPD_FIX_PDOP | GPS_GPD_FIX_VDOP));
}

static void test_hemispheres_and_dates(void)
{
	struct gps_gpd_nmea nmea;

	gps_gpd_nmea_init(&nmea);
	/* South and west are negative; a year after 2000, a fraction of a
	 * second. */
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GNRMC,000000.50,A,3351.6000,S,07040.2000,W,"
			    "0.0,,010124,,,A")));
	CHECK(NEAR(nmea.fix.latitude, -(33.0 + 51.6 / 60)));
	CHECK(NEAR(nmea.fix.longitude, -(70.0 + 40.2 / 60)));
	/* 2024-01-01 00:00:00.5 UTC; a leap day later in the year. */
	CHECK(NEAR(nmea.fix.time, 1704067200.5));
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GNRMC,120000,A,3351.6000,S,07040.2000,W,"
			    "0.0,,010324,,,A")));
	CHECK(NEAR(nmea.fix.time, 1709294400.0));
	/* Standing still, the receiver gives no course. */
	CHECK(nmea.fix.has & GPS_GPD_FIX_SPEED);
	CHECK(NEAR(nmea.fix.speed, 0));
	CHECK(!(nmea.fix.has & GPS_GPD_FIX_COURSE));
	/* GLL and VTG, for the receivers that write them. */
	gps_gpd_nmea_init(&nmea);
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GPGLL,4916.45,N,12311.12,W,225444,A,A")));
	CHECK(NEAR(nmea.fix.latitude, 49.0 + 16.45 / 60));
	CHECK(NEAR(nmea.fix.longitude, -(123.0 + 11.12 / 60)));
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GPVTG,054.7,T,034.4,M,005.5,N,010.2,K,A")));
	CHECK(NEAR(nmea.fix.course, 54.7));
	CHECK(NEAR(nmea.fix.speed, 5.5 * 0.514444));
}

static void test_no_fix(void)
{
	struct gps_gpd_nmea nmea;
	const struct gps_gpd_fix *fix = &nmea.fix;

	gps_gpd_nmea_init(&nmea);
	/* What a receiver writes before its first fix: empty fields. */
	CHECK(
	    gps_gpd_nmea_feed(&nmea, sentence("GPGGA,,,,,,0,00,99.99,,,,,,")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPRMC,,V,,,,,,,,,,N")));
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GPGSA,A,1,,,,,,,,,,,,,99.99,99.99,99.99")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPGLL,,,,,,V,N")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPVTG,,,,,,,,,N")));
	CHECK(!(fix->has &
		(GPS_GPD_FIX_POSITION | GPS_GPD_FIX_ALTITUDE |
		 GPS_GPD_FIX_SPEED | GPS_GPD_FIX_COURSE | GPS_GPD_FIX_TIME)));
	CHECK(fix->has & GPS_GPD_FIX_QUALITY);
	CHECK(fix->quality == GPS_GPD_QUALITY_NONE);
	CHECK(fix->mode == GPS_GPD_MODE_NONE);
	CHECK(fix->used == 0);

	/* A fix, then the receiver loses it: the position goes. */
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,"
			    "545.4,M,46.9,M,,")));
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GPRMC,123519,A,4807.038,N,01131.000,E,022.4,"
			    "084.4,230394,003.1,W")));
	CHECK(fix->has & GPS_GPD_FIX_POSITION);
	CHECK(gps_gpd_nmea_feed(&nmea,
				sentence("GPRMC,123520,V,,,,,,,230394,,,N")));
	CHECK(!(fix->has & (GPS_GPD_FIX_POSITION | GPS_GPD_FIX_ALTITUDE |
			    GPS_GPD_FIX_SPEED | GPS_GPD_FIX_COURSE)));
	/* The clock of the receiver still runs. */
	CHECK(fix->has & GPS_GPD_FIX_TIME);
	CHECK(NEAR(fix->time, 764426120.0));
	CHECK(
	    gps_gpd_nmea_feed(&nmea, sentence("GPGGA,123520,,,,,0,00,,,,,,,")));
	CHECK(fix->quality == GPS_GPD_QUALITY_NONE);
}

static void test_satellites_in_view(void)
{
	struct gps_gpd_nmea nmea;

	gps_gpd_nmea_init(&nmea);
	CHECK(gps_gpd_nmea_feed(&nmea,
				"$GPGSV,2,1,08,01,40,083,46,02,17,308,41,12,07,"
				"344,39,14,22,228,45*75"));
	CHECK(nmea.fix.has & GPS_GPD_FIX_VIEW);
	CHECK(nmea.fix.view == 8);
	/* Each system counts its satellites; a new count replaces its last. */
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GLGSV,1,1,03,65,10,100,30")));
	CHECK(nmea.fix.view == 11);
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPGSV,1,1,06,01,40,083,46")));
	CHECK(nmea.fix.view == 9);
	/* More systems than are told apart change nothing. */
	for (int i = 0; i < GPS_GPD_NMEA_TALKERS + 2; i++) {
		char fields[32];

		snprintf(fields, sizeof(fields), "X%cGSV,1,1,00", 'A' + i);
		CHECK(gps_gpd_nmea_feed(&nmea, sentence(fields)));
	}
	CHECK(nmea.fix.view == 9);
}

static void test_satellites_received(void)
{
	static const char *const group[] = {
	    /* What a receiver indoors writes: two satellites of twelve. */
	    "$GPGSV,3,1,12,05,17,288,24,26,42,055,25,13,82,252,,22,69,358,*76",
	    "$GPGSV,3,2,12,03,65,345,,02,57,162,,32,56,042,,31,45,096,*74",
	    "$GPGSV,3,3,12,18,44,309,,06,38,313,,07,36,151,,30,30,154,*72",
	};
	struct gps_gpd_nmea nmea;
	const struct gps_gpd_fix *fix = &nmea.fix;

	gps_gpd_nmea_init(&nmea);
	/* Nothing is told before the last sentence of the group. */
	CHECK(gps_gpd_nmea_feed(&nmea, group[0]));
	CHECK(gps_gpd_nmea_feed(&nmea, group[1]));
	CHECK(!(fix->has & GPS_GPD_FIX_RECEIVED));
	CHECK(gps_gpd_nmea_feed(&nmea, group[2]));
	CHECK(fix->has & GPS_GPD_FIX_RECEIVED);
	CHECK(fix->view == 12 && fix->received == 2 && fix->signal == 25);
	/* A group that lost a sentence, or its start, leaves the count. */
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPGSV,3,1,12,05,17,288,40")));
	CHECK(gps_gpd_nmea_feed(&nmea, group[2]));
	CHECK(gps_gpd_nmea_feed(&nmea, group[1]));
	CHECK(gps_gpd_nmea_feed(&nmea, group[2]));
	CHECK(fix->received == 2 && fix->signal == 25);
	/* The systems add up, the strongest signal is the one of them all. */
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GLGSV,1,1,02,65,10,100,38,66,20,200,31")));
	CHECK(fix->view == 14 && fix->received == 4 && fix->signal == 38);
	/* A signal of 0 is none. */
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GLGSV,1,1,02,65,10,100,00,66,20,200,")));
	CHECK(fix->received == 2 && fix->signal == 25);
	/* No satellite at all is a count too. */
	gps_gpd_nmea_init(&nmea);
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPGSV,1,1,00")));
	CHECK(fix->has & GPS_GPD_FIX_RECEIVED);
	CHECK(fix->received == 0 && fix->signal == 0);
}

static void test_satellites_on_two_bands(void)
{
	struct gps_gpd_nmea nmea;
	const struct gps_gpd_fix *fix = &nmea.fix;

	/* NMEA 4.10 ends the sentence with the band: the second one tells
	 * satellites that are counted already. */
	gps_gpd_nmea_init(&nmea);
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GPGSV,1,1,02,01,40,083,46,02,17,308,41,1")));
	CHECK(
	    gps_gpd_nmea_feed(&nmea, sentence("GPGSV,1,1,01,01,40,083,50,8")));
	CHECK(fix->view == 2 && fix->received == 2 && fix->signal == 46);
}

static void test_damaged_fields(void)
{
	struct gps_gpd_nmea nmea, before;

	gps_gpd_nmea_init(&nmea);
	CHECK(gps_gpd_nmea_feed(
	    &nmea, sentence("GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,"
			    "545.4,M,46.9,M,,")));
	before = nmea;
	/* No whole sentence: the fix is left alone. */
	CHECK(!gps_gpd_nmea_feed(&nmea, "$GPGGA,123520,,,,,0,00,,,,,,,*00"));
	CHECK(!gps_gpd_nmea_feed(&nmea, "$GPGGA,123520,4807.038,N,0113"));
	CHECK(!gps_gpd_nmea_feed(&nmea, ""));
	CHECK(same(&nmea.fix, &before.fix));
	/* Whole sentences that say nothing of a fix, or too little. */
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPTXT,01,01,02,ANTENNA OK")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("PUBX,00,123519")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPGGA,123519")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPRMC,123519,A")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPGSA,A,3")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPGSV,1")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPVTG,1")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GPGLL,1")));
	CHECK(gps_gpd_nmea_feed(&nmea, sentence("GGA,1,2,3")));
	CHECK(same(&nmea.fix, &before.fix));
	/* A position that is none: minutes past 59, a pole too far, letters,
	 * a hemisphere that is none. The fix has no position then. */
	{
		static const char *const bad[] = {
		    "GPGGA,1,4860.000,N,01131.000,E,1,08,0.9,5,M,,M,,",
		    "GPGGA,1,9100.000,N,01131.000,E,1,08,0.9,5,M,,M,,",
		    "GPGGA,1,4807.038,N,18100.000,E,1,08,0.9,5,M,,M,,",
		    "GPGGA,1,48x7.038,N,01131.000,E,1,08,0.9,5,M,,M,,",
		    "GPGGA,1,4807.038,X,01131.000,E,1,08,0.9,5,M,,M,,",
		    "GPGGA,1,4807.038,N,01131.000,N,1,08,0.9,5,M,,M,,",
		    "GPGGA,1,-4807.038,N,01131.000,E,1,08,0.9,5,M,,M,,",
		    "GPRMC,1,A,4807.038,NN,01131.000,E,1,2,230394,,",
		};

		for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
			nmea = before;
			CHECK(gps_gpd_nmea_feed(&nmea, sentence(bad[i])));
			CHECK(!(nmea.fix.has & GPS_GPD_FIX_POSITION));
		}
	}
	/* A date or a time that is none gives no time. */
	{
		static const char *const bad[] = {
		    "GPRMC,123519,A,4807.038,N,01131.000,E,1,2,320394,,",
		    "GPRMC,123519,A,4807.038,N,01131.000,E,1,2,231394,,",
		    "GPRMC,123519,A,4807.038,N,01131.000,E,1,2,2303,,",
		    "GPRMC,243519,A,4807.038,N,01131.000,E,1,2,230394,,",
		    "GPRMC,126019,A,4807.038,N,01131.000,E,1,2,230394,,",
		    "GPRMC,1235xx,A,4807.038,N,01131.000,E,1,2,230394,,",
		    "GPRMC,1235,A,4807.038,N,01131.000,E,1,2,230394,,",
		};

		for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
			gps_gpd_nmea_init(&nmea);
			CHECK(gps_gpd_nmea_feed(&nmea, sentence(bad[i])));
			CHECK(!(nmea.fix.has & GPS_GPD_FIX_TIME));
			CHECK(nmea.fix.has & GPS_GPD_FIX_POSITION);
		}
	}
}

int main(void)
{
	test_valid();
	test_invalid();
	test_fix();
	test_hemispheres_and_dates();
	test_no_fix();
	test_satellites_in_view();
	test_satellites_received();
	test_satellites_on_two_bands();
	test_damaged_fields();
	if (failures)
		return 1;
	puts("nmea tests passed");
	return 0;
}
