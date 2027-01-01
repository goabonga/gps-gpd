/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "nmea.h"

#include <string.h>

#define FIELDS 32
#define KNOT 0.514444 /* metres per second */

void gps_gpd_nmea_init(struct gps_gpd_nmea *nmea)
{
	memset(nmea, 0, sizeof(*nmea));
}

static int hex(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	return -1;
}

/* The length of the fields of a whole sentence, 0 for anything else. */
static size_t body(const char *line)
{
	const char *star;
	unsigned sum = 0;
	size_t length;

	if (line[0] != '$')
		return 0;
	star = strchr(line, '*');
	if (!star || hex(star[1]) < 0 || hex(star[2]) < 0)
		return 0;
	/* Nothing but the end of the line follows the checksum. */
	for (const char *p = star + 3; *p; p++)
		if (*p != '\r' && *p != '\n')
			return 0;
	length = (size_t)(star - line) - 1;
	if (length < 5 || length >= GPS_GPD_NMEA_MAX)
		return 0;
	for (size_t i = 1; i <= length; i++) {
		unsigned char c = (unsigned char)line[i];

		if (c < 32 || c > 126)
			return 0;
		sum ^= c;
	}
	return sum == (unsigned)(hex(star[1]) * 16 + hex(star[2])) ? length : 0;
}

bool gps_gpd_nmea_valid(const char *line)
{
	return body(line) != 0;
}

/* A decimal number, whatever the locale; false for an empty field or for
 * anything else. */
static bool number(const char *text, double *out)
{
	double value = 0, scale = 1;
	bool negative = *text == '-', digits = false;

	if (negative)
		text++;
	for (; *text >= '0' && *text <= '9'; text++, digits = true)
		value = value * 10 + (*text - '0');
	if (*text == '.')
		for (text++; *text >= '0' && *text <= '9';
		     text++, digits = true) {
			scale /= 10;
			value += (*text - '0') * scale;
		}
	if (*text || !digits)
		return false;
	*out = negative ? -value : value;
	return true;
}

static bool count(const char *text, uint32_t *out)
{
	double value;

	if (!number(text, &value) || value < 0 || value > 1000)
		return false;
	*out = (uint32_t)value;
	return true;
}

/* An angle written as degrees and minutes, "4807.038", with its hemisphere:
 * degrees, negative in the south and in the west. */
static bool angle(const char *text, const char *hemisphere, double most,
		  double *out)
{
	double value, degrees, minutes;
	char side = hemisphere[0];

	if (!number(text, &value) || value < 0 || !side || hemisphere[1])
		return false;
	degrees = (double)(long)(value / 100);
	minutes = value - degrees * 100;
	value = degrees + minutes / 60;
	if (minutes >= 60 || value > most)
		return false;
	if (most > 90 ? side == 'W' : side == 'S')
		value = -value;
	else if (most > 90 ? side != 'E' : side != 'N')
		return false;
	*out = value;
	return true;
}

static bool position(struct gps_gpd_fix *fix, char **f)
{
	double latitude, longitude;

	if (!angle(f[0], f[1], 90, &latitude) ||
	    !angle(f[2], f[3], 180, &longitude))
		return false;
	fix->latitude = latitude;
	fix->longitude = longitude;
	fix->has |= GPS_GPD_FIX_POSITION;
	return true;
}

/* Sets a field of the fix from its text, or forgets it when it is empty. */
static void measure(struct gps_gpd_fix *fix, uint32_t field, const char *text,
		    double factor, double *out)
{
	double value;

	if (number(text, &value)) {
		*out = value * factor;
		fix->has |= field;
	} else {
		fix->has &= ~field;
	}
}

/* The days from the epoch to a date of the Gregorian calendar. */
static long days(long year, long month, long day)
{
	long era, yoe, doy, doe;

	year -= month <= 2;
	era = (year >= 0 ? year : year - 399) / 400;
	yoe = year - era * 400;
	doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
	doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

/* The time of "hhmmss.sss" on the date "ddmmyy". */
static void moment(struct gps_gpd_fix *fix, const char *clock, const char *date)
{
	double seconds;
	long d, m, y, hours, minutes;

	if (strlen(date) != 6 || strlen(clock) < 6 ||
	    strspn(date, "0123456789") != 6 ||
	    strspn(clock, "0123456789") < 6 || !number(clock + 4, &seconds))
		return;
	d = (date[0] - '0') * 10 + (date[1] - '0');
	m = (date[2] - '0') * 10 + (date[3] - '0');
	y = (date[4] - '0') * 10 + (date[5] - '0');
	hours = (clock[0] - '0') * 10 + (clock[1] - '0');
	minutes = (clock[2] - '0') * 10 + (clock[3] - '0');
	if (d < 1 || d > 31 || m < 1 || m > 12 || hours > 23 || minutes > 59 ||
	    seconds >= 61)
		return;
	/* Two digits of a year: the receivers were made after 1980. */
	y += y < 80 ? 2000 : 1900;
	fix->time = (double)days(y, m, d) * 86400 + (double)hours * 3600 +
		    (double)minutes * 60 + seconds;
	fix->has |= GPS_GPD_FIX_TIME;
}

/* $--GGA,time,lat,N,lon,E,quality,used,hdop,altitude,M,... */
static void gga(struct gps_gpd_fix *fix, char **f, size_t n)
{
	uint32_t quality = 0;

	if (n < 10)
		return;
	count(f[6], &quality);
	fix->quality = quality;
	fix->has |= GPS_GPD_FIX_QUALITY;
	if (count(f[7], &fix->used))
		fix->has |= GPS_GPD_FIX_USED;
	measure(fix, GPS_GPD_FIX_HDOP, f[8], 1, &fix->hdop);
	if (!quality || !position(fix, f + 2)) {
		fix->has &= ~(GPS_GPD_FIX_POSITION | GPS_GPD_FIX_ALTITUDE);
		return;
	}
	measure(fix, GPS_GPD_FIX_ALTITUDE, f[9], 1, &fix->altitude);
}

/* $--RMC,time,status,lat,N,lon,E,knots,course,date,... */
static void rmc(struct gps_gpd_fix *fix, char **f, size_t n)
{
	if (n < 10)
		return;
	moment(fix, f[1], f[9]);
	if (f[2][0] != 'A' || !position(fix, f + 3)) {
		fix->has &= ~(GPS_GPD_FIX_POSITION | GPS_GPD_FIX_ALTITUDE |
			      GPS_GPD_FIX_SPEED | GPS_GPD_FIX_COURSE);
		return;
	}
	measure(fix, GPS_GPD_FIX_SPEED, f[7], KNOT, &fix->speed);
	measure(fix, GPS_GPD_FIX_COURSE, f[8], 1, &fix->course);
}

/* $--GSA,selection,mode,12 satellites,pdop,hdop,vdop */
static void gsa(struct gps_gpd_fix *fix, char **f, size_t n)
{
	uint32_t mode;

	if (n < 18)
		return;
	if (count(f[2], &mode) && mode >= GPS_GPD_MODE_NONE &&
	    mode <= GPS_GPD_MODE_3D) {
		fix->mode = mode;
		fix->has |= GPS_GPD_FIX_MODE;
	}
	measure(fix, GPS_GPD_FIX_PDOP, f[15], 1, &fix->pdop);
	measure(fix, GPS_GPD_FIX_HDOP, f[16], 1, &fix->hdop);
	measure(fix, GPS_GPD_FIX_VDOP, f[17], 1, &fix->vdop);
}

/*
 * Counts the satellites of a GSV sentence that have a signal. A group of
 * sentences tells them all: it counts once its last one is read, unless one
 * was lost on the way.
 */
static void hear(struct gps_gpd_nmea_view *view, char **f, size_t n)
{
	uint32_t sentences, sentence, signal;

	if (!count(f[1], &sentences) || !count(f[2], &sentence))
		return;
	if (sentence == 1) {
		view->next = 1;
		view->heard = 0;
		view->best = 0;
	}
	if (!sentence || sentence != view->next) {
		view->next = 0;
		return;
	}
	view->next++;
	/* Four fields each: number, elevation, azimuth, signal. */
	for (size_t i = 7; i < n; i += 4) {
		if (!count(f[i], &signal) || !signal)
			continue;
		view->heard++;
		if (signal > view->best)
			view->best = signal;
	}
	if (sentence != sentences)
		return;
	view->told = true;
	view->received = view->heard;
	view->signal = view->best;
}

/* $--GSV,sentences,sentence,in view,4 x (number, elevation, azimuth,
 * signal),[band]: each system counts its own. */
static void gsv(struct gps_gpd_nmea *nmea, char **f, size_t n)
{
	uint32_t seen;
	size_t at = 0;
	char band = '\0';

	if (n < 4 || !count(f[3], &seen))
		return;
	while (at < nmea->talkers &&
	       memcmp(nmea->view[at].id, f[0] + 1, 2) != 0)
		at++;
	if (at == GPS_GPD_NMEA_TALKERS)
		return;
	if (n % 4 == 1)
		band = f[n - 1][0];
	if (at == nmea->talkers) {
		memcpy(nmea->view[nmea->talkers++].id, f[0] + 1, 2);
		nmea->view[at].band = band;
	}
	if (band != nmea->view[at].band)
		return;
	nmea->view[at].count = seen;
	hear(&nmea->view[at], f, n);
	nmea->fix.view = 0;
	nmea->fix.received = 0;
	nmea->fix.signal = 0;
	for (size_t i = 0; i < nmea->talkers; i++) {
		const struct gps_gpd_nmea_view *view = &nmea->view[i];

		nmea->fix.view += view->count;
		nmea->fix.received += view->received;
		if (view->signal > nmea->fix.signal)
			nmea->fix.signal = view->signal;
		if (view->told)
			nmea->fix.has |= GPS_GPD_FIX_RECEIVED;
	}
	nmea->fix.has |= GPS_GPD_FIX_VIEW;
}

/* $--VTG,course,T,course,M,knots,N,km/h,K,mode */
static void vtg(struct gps_gpd_fix *fix, char **f, size_t n)
{
	if (n < 9 || (n > 9 && f[9][0] == 'N'))
		return;
	measure(fix, GPS_GPD_FIX_COURSE, f[1], 1, &fix->course);
	measure(fix, GPS_GPD_FIX_SPEED, f[5], KNOT, &fix->speed);
}

/* $--GLL,lat,N,lon,E,time,status,... */
static void gll(struct gps_gpd_fix *fix, char **f, size_t n)
{
	if (n < 7)
		return;
	if (f[6][0] != 'A' || !position(fix, f + 1))
		fix->has &= ~(GPS_GPD_FIX_POSITION | GPS_GPD_FIX_ALTITUDE);
}

bool gps_gpd_nmea_feed(struct gps_gpd_nmea *nmea, const char *line)
{
	char text[GPS_GPD_NMEA_MAX + 1], *f[FIELDS];
	size_t length = body(line), n = 0;
	const char *type;

	if (!length)
		return false;
	memcpy(text, line, length + 1);
	text[length + 1] = '\0';
	f[n++] = text;
	for (char *p = text; *p && n < FIELDS; p++) {
		if (*p != ',')
			continue;
		*p = '\0';
		f[n++] = p + 1;
	}
	/* "$", two letters of the talker, three of the sentence; the
	 * proprietary sentences ("$P...") say nothing of a fix. */
	if (strlen(f[0]) != 6 || f[0][1] == 'P')
		return true;
	type = f[0] + 3;
	if (!strcmp(type, "GGA"))
		gga(&nmea->fix, f, n);
	else if (!strcmp(type, "RMC"))
		rmc(&nmea->fix, f, n);
	else if (!strcmp(type, "GSA"))
		gsa(&nmea->fix, f, n);
	else if (!strcmp(type, "GSV"))
		gsv(nmea, f, n);
	else if (!strcmp(type, "VTG"))
		vtg(&nmea->fix, f, n);
	else if (!strcmp(type, "GLL"))
		gll(&nmea->fix, f, n);
	return true;
}
