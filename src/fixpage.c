/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "fixpage.h"

#include <ctui/text.h>
#include <ctui/theme.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* The widest label and the gap after it. */
#define LABEL_COLUMNS 12

static bool has(const struct gps_gpd_snapshot *s, uint32_t field)
{
	return s->has_fix && (s->fix.has & field) == field;
}

static bool reading(const struct gps_gpd_snapshot *s)
{
	return s->has_device && s->device.state == GPS_GPD_DEVICE_READING;
}

static const char *quality_name(uint32_t quality)
{
	static const char *const names[] = {
	    [GPS_GPD_QUALITY_GPS] = "GPS",
	    [GPS_GPD_QUALITY_DGPS] = "differential GPS",
	    [GPS_GPD_QUALITY_PPS] = "PPS",
	    [GPS_GPD_QUALITY_RTK] = "RTK",
	    [GPS_GPD_QUALITY_FLOAT_RTK] = "float RTK",
	    [GPS_GPD_QUALITY_ESTIMATED] = "estimated",
	};

	return quality < sizeof(names) / sizeof(names[0]) && names[quality]
		   ? names[quality]
		   : NULL;
}

/* "2D" or "3D" when the receiver said which, NULL otherwise. */
static const char *mode_name(const struct gps_gpd_snapshot *s)
{
	if (!has(s, GPS_GPD_FIX_MODE))
		return NULL;
	return s->fix.mode == GPS_GPD_MODE_3D	? "3D"
	       : s->fix.mode == GPS_GPD_MODE_2D ? "2D"
						: NULL;
}

static void fix_line(const struct gps_gpd_snapshot *s, char *out, size_t size)
{
	const char *mode = mode_name(s);
	const char *quality =
	    has(s, GPS_GPD_FIX_QUALITY) ? quality_name(s->fix.quality) : NULL;

	if (!has(s, GPS_GPD_FIX_POSITION))
		snprintf(out, size, "none");
	else if (mode && quality)
		snprintf(out, size, "%s, %s", mode, quality);
	else
		snprintf(out, size, "%s",
			 mode	   ? mode
			 : quality ? quality
				   : "yes");
}

/* A course as one of the eight winds. */
static const char *wind(double course)
{
	static const char *const winds[] = {"N", "NE", "E", "SE",
					    "S", "SW", "W", "NW"};
	double turned = fmod(course, 360);

	if (turned < 0)
		turned += 360;
	return winds[(int)((turned + 22.5) / 45) % 8];
}

static void time_line(double seconds, char *out, size_t size)
{
	time_t whole = (time_t)floor(seconds);
	struct tm tm;

	if (!gmtime_r(&whole, &tm) ||
	    !strftime(out, size, "%Y-%m-%d %H:%M:%S UTC", &tm))
		snprintf(out, size, "unknown");
}

static void satellites_line(const struct gps_gpd_snapshot *s, char *out,
			    size_t size)
{
	if (has(s, GPS_GPD_FIX_USED | GPS_GPD_FIX_VIEW))
		snprintf(out, size, "%lu used, %lu in view",
			 (unsigned long)s->fix.used,
			 (unsigned long)s->fix.view);
	else if (has(s, GPS_GPD_FIX_USED))
		snprintf(out, size, "%lu used", (unsigned long)s->fix.used);
	else
		snprintf(out, size, "%lu in view", (unsigned long)s->fix.view);
}

static void received_line(const struct gps_gpd_snapshot *s, char *out,
			  size_t size)
{
	if (s->fix.received)
		snprintf(out, size, "%lu, up to %lu dB-Hz",
			 (unsigned long)s->fix.received,
			 (unsigned long)s->fix.signal);
	else
		snprintf(out, size, "none");
}

static void precision_line(const struct gps_gpd_snapshot *s, char *out,
			   size_t size)
{
	static const struct {
		uint32_t field;
		const char *name;
	} parts[] = {{GPS_GPD_FIX_HDOP, "HDOP"},
		     {GPS_GPD_FIX_VDOP, "VDOP"},
		     {GPS_GPD_FIX_PDOP, "PDOP"}};
	const double values[] = {s->fix.hdop, s->fix.vdop, s->fix.pdop};
	size_t used = 0;

	out[0] = '\0';
	for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
		int n;

		if (!has(s, parts[i].field) || used >= size)
			continue;
		n = snprintf(out + used, size - used, "%s%s %.1f",
			     used ? ", " : "", parts[i].name, values[i]);
		if (n > 0)
			used += (size_t)n;
	}
}

size_t gps_gpd_fixpage_lines(const struct gps_gpd_snapshot *s,
			     struct gps_gpd_fixline *lines)
{
	size_t n = 0;
	struct gps_gpd_fixline *line;

#define LINE(name) (line = &lines[n++], line->label = (name), line->value)
#define SIZE sizeof(line->value)
	if (s->has_device && s->device.state != GPS_GPD_DEVICE_NONE)
		snprintf(LINE("Device"), SIZE, "%s, %lu baud", s->device.path,
			 (unsigned long)s->device.baud);
	if (!reading(s) || !s->has_fix)
		return n;
	fix_line(s, LINE("Fix"), SIZE);
	if (has(s, GPS_GPD_FIX_POSITION)) {
		snprintf(LINE("Latitude"), SIZE, "%.6f %c",
			 fabs(s->fix.latitude),
			 s->fix.latitude < 0 ? 'S' : 'N');
		snprintf(LINE("Longitude"), SIZE, "%.6f %c",
			 fabs(s->fix.longitude),
			 s->fix.longitude < 0 ? 'W' : 'E');
	}
	if (has(s, GPS_GPD_FIX_ALTITUDE))
		snprintf(LINE("Altitude"), SIZE, "%.1f m", s->fix.altitude);
	if (has(s, GPS_GPD_FIX_SPEED))
		snprintf(LINE("Speed"), SIZE, "%.1f km/h", s->fix.speed * 3.6);
	if (has(s, GPS_GPD_FIX_COURSE))
		snprintf(LINE("Course"), SIZE, "%.1f deg (%s)", s->fix.course,
			 wind(s->fix.course));
	if (has(s, GPS_GPD_FIX_TIME))
		time_line(s->fix.time, LINE("Time"), SIZE);
	if (has(s, GPS_GPD_FIX_USED) || has(s, GPS_GPD_FIX_VIEW))
		satellites_line(s, LINE("Satellites"), SIZE);
	if (has(s, GPS_GPD_FIX_RECEIVED))
		received_line(s, LINE("Received"), SIZE);
	if (has(s, GPS_GPD_FIX_HDOP) || has(s, GPS_GPD_FIX_VDOP) ||
	    has(s, GPS_GPD_FIX_PDOP))
		precision_line(s, LINE("Precision"), SIZE);
#undef LINE
#undef SIZE
	return n;
}

bool gps_gpd_fixpage_status(const struct gps_gpd_snapshot *s, char *out,
			    size_t size, bool *failure)
{
	*failure = false;
	out[0] = '\0';
	if (!s->has_device) {
		snprintf(out, size, "gps-daemon says nothing of a receiver.");
	} else if (s->device.state == GPS_GPD_DEVICE_PROBING) {
		snprintf(out, size,
			 "Listening to %s at %lu baud for a GPS receiver.",
			 s->device.path, (unsigned long)s->device.baud);
	} else if (s->device.state == GPS_GPD_DEVICE_NONE && s->device.error) {
		*failure = true;
		snprintf(out, size, "gps-daemon cannot open %s: %s.",
			 s->device.path, strerror(s->device.error));
	} else if (s->device.state == GPS_GPD_DEVICE_NONE) {
		snprintf(out, size,
			 "No GPS receiver: gps-daemon is looking for one.");
	} else if (!has(s, GPS_GPD_FIX_POSITION)) {
		snprintf(out, size, "%s has no fix yet.", s->device.path);
	}
	return out[0] != '\0';
}

const char *gps_gpd_fixpage_state(const struct gps_gpd_snapshot *s)
{
	if (!s->has_device || s->device.state == GPS_GPD_DEVICE_NONE)
		return "no receiver";
	if (s->device.state == GPS_GPD_DEVICE_PROBING)
		return "searching";
	if (!has(s, GPS_GPD_FIX_POSITION))
		return "no fix";
	if (has(s, GPS_GPD_FIX_MODE) && s->fix.mode == GPS_GPD_MODE_3D)
		return "3D fix";
	if (has(s, GPS_GPD_FIX_MODE) && s->fix.mode == GPS_GPD_MODE_2D)
		return "2D fix";
	return "fix";
}

void gps_gpd_fixpage_draw(const struct gps_gpd_snapshot *s, int y, int x,
			  int height, int width)
{
	struct gps_gpd_fixline lines[GPS_GPD_FIXPAGE_LINES];
	size_t count = gps_gpd_fixpage_lines(s, lines);
	char status[GPS_GPD_DEVICE_PATH + 96];
	bool failure;
	int row = 0;

	if (height < 1 || width < 1)
		return;
	if (gps_gpd_fixpage_status(s, status, sizeof(status), &failure))
		/* On a few rows when the columns are few; a blank row
		 * follows. */
		row = 1 + ctui_wrapped(y, x, width, height < 3 ? height : 3,
				       status,
				       ctui_attr(failure ? CTUI_PAIR_ERROR
							 : CTUI_PAIR_MUTED,
						 false));
	for (size_t i = 0; i < count && row < height; i++, row++) {
		ctui_put(y + row, x, width, lines[i].label,
			 ctui_attr(CTUI_PAIR_MUTED, false));
		if (width > LABEL_COLUMNS)
			ctui_put(y + row, x + LABEL_COLUMNS,
				 width - LABEL_COLUMNS, lines[i].value,
				 ctui_attr(CTUI_PAIR_BODY, false));
	}
}
