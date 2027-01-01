/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_FIX_H
#define GPS_GPD_FIX_H

#include <stdint.h>

/* What a fix holds: a receiver gives some of it only, and less without a
 * fix. */
#define GPS_GPD_FIX_POSITION UINT32_C(0x001) /* latitude and longitude */
#define GPS_GPD_FIX_ALTITUDE UINT32_C(0x002)
#define GPS_GPD_FIX_SPEED UINT32_C(0x004)
#define GPS_GPD_FIX_COURSE UINT32_C(0x008)
#define GPS_GPD_FIX_TIME UINT32_C(0x010)
#define GPS_GPD_FIX_QUALITY UINT32_C(0x020)
#define GPS_GPD_FIX_MODE UINT32_C(0x040)
#define GPS_GPD_FIX_USED UINT32_C(0x080)
#define GPS_GPD_FIX_VIEW UINT32_C(0x100)
#define GPS_GPD_FIX_HDOP UINT32_C(0x200)
#define GPS_GPD_FIX_VDOP UINT32_C(0x400)
#define GPS_GPD_FIX_PDOP UINT32_C(0x800)
#define GPS_GPD_FIX_RECEIVED UINT32_C(0x1000) /* received and signal */

/* The quality of a fix, as the GGA sentence numbers it. */
enum gps_gpd_fix_quality {
	GPS_GPD_QUALITY_NONE = 0,
	GPS_GPD_QUALITY_GPS = 1,
	GPS_GPD_QUALITY_DGPS = 2,
	GPS_GPD_QUALITY_PPS = 3,
	GPS_GPD_QUALITY_RTK = 4,
	GPS_GPD_QUALITY_FLOAT_RTK = 5,
	GPS_GPD_QUALITY_ESTIMATED = 6,
};

/* The dimensions of a fix, as the GSA sentence numbers them. */
enum gps_gpd_fix_mode {
	GPS_GPD_MODE_NONE = 1,
	GPS_GPD_MODE_2D = 2,
	GPS_GPD_MODE_3D = 3,
};

/* What a receiver last said; has tells the fields that are known. */
struct gps_gpd_fix {
	uint32_t has;	  /* GPS_GPD_FIX_*, or'ed */
	uint32_t quality; /* enum gps_gpd_fix_quality */
	uint32_t mode;	  /* enum gps_gpd_fix_mode */
	/* The satellites used for the fix, and those in view. */
	uint32_t used, view;
	/* Those in view whose signal is received, and the strongest of the
	 * signals in dB-Hz, 0 when none is. */
	uint32_t received, signal;
	double latitude, longitude; /* degrees, north and east positive */
	double altitude;	    /* metres above the mean sea level */
	double speed;		    /* metres per second over the ground */
	double course;		    /* degrees from the true north */
	double time;		    /* seconds since the epoch, UTC */
	double hdop, vdop, pdop;
};

#endif /* GPS_GPD_FIX_H */
