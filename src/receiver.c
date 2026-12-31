/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "receiver.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <termios.h>
#include <unistd.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
/* The devices of a directory looked at in one scan. */
#define CANDIDATES 32

/* The rates a serial line can have. */
static const struct {
	uint32_t baud;
	speed_t speed;
} speeds[] = {
    {4800, B4800},     {9600, B9600},	  {19200, B19200},
    {38400, B38400},   {57600, B57600},	  {115200, B115200},
    {230400, B230400}, {460800, B460800}, {921600, B921600},
};

/* The rates listened at, the usual ones first. */
static const uint32_t probed[] = {9600, 4800, 38400, 115200, 57600, 19200};

/* How the devices of the USB receivers are named: those of the serial
 * adapters and those of the modems (CDC ACM). */
static const char *const prefixes[] = {"ttyUSB", "ttyACM"};

bool gps_gpd_parse_baud(const char *text, uint32_t *baud)
{
	char *end;
	unsigned long value;

	errno = 0;
	value = strtoul(text, &end, 10);
	if (errno || end == text || *end || text[0] == '-')
		return false;
	for (size_t i = 0; i < COUNT(speeds); i++)
		if (speeds[i].baud == value) {
			*baud = speeds[i].baud;
			return true;
		}
	return false;
}

/* Copies the path of a device, cut to what a path may be. */
static void copy_path(char *out, const char *path)
{
	size_t length = strnlen(path, GPS_GPD_DEVICE_PATH - 1);

	memcpy(out, path, length);
	out[length] = '\0';
}

static bool candidate_name(const char *name)
{
	for (size_t i = 0; i < COUNT(prefixes); i++)
		if (!strncmp(name, prefixes[i], strlen(prefixes[i])))
			return true;
	return false;
}

/* The directory to watch and the name of the forced device in it. */
static void forced_parts(const struct gps_gpd_receiver *r, char *directory,
			 size_t size, const char **name)
{
	const char *slash = strrchr(r->forced, '/');

	*name = slash ? slash + 1 : r->forced;
	if (!slash)
		snprintf(directory, size, ".");
	else if (slash == r->forced)
		snprintf(directory, size, "/");
	else
		snprintf(directory, size, "%.*s", (int)(slash - r->forced),
			 r->forced);
}

void gps_gpd_receiver_init(struct gps_gpd_receiver *r, const char *directory,
			   const char *device, uint32_t baud)
{
	char watched[GPS_GPD_DEVICE_PATH];
	const char *name;

	memset(r, 0, sizeof(*r));
	copy_path(r->directory, directory);
	if (device)
		copy_path(r->forced, device);
	r->forced_baud = baud;
	r->probe = 2;
	r->silence = 5;
	r->rescan = 2;
	r->retry = 30;
	r->fd = -1;
	gps_gpd_nmea_init(&r->nmea);
	copy_path(watched, r->directory);
	if (r->forced[0])
		forced_parts(r, watched, sizeof(watched), &name);
	/* Without a watch the directory is still read again and again. */
	r->watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (r->watch >= 0 &&
	    inotify_add_watch(r->watch, watched,
			      IN_CREATE | IN_DELETE | IN_ATTRIB | IN_MOVED_TO |
				  IN_MOVED_FROM) < 0) {
		close(r->watch);
		r->watch = -1;
	}
}

static void forget_device(struct gps_gpd_receiver *r)
{
	if (r->fd >= 0)
		close(r->fd);
	r->fd = -1;
	memset(&r->device, 0, sizeof(r->device));
	gps_gpd_nmea_init(&r->nmea);
	r->length = 0;
	r->overflow = false;
}

void gps_gpd_receiver_close(struct gps_gpd_receiver *r)
{
	forget_device(r);
	if (r->watch >= 0)
		close(r->watch);
	r->watch = -1;
}

/* Sets a device aside until a time, with the reason it could not be opened
 * if that is why. */
static void reject(struct gps_gpd_receiver *r, const char *path, double until,
		   int error)
{
	size_t at = 0;

	while (at < r->rejected_count &&
	       strcmp(r->rejected[at].path, path) != 0)
		at++;
	if (at == GPS_GPD_RECEIVER_REJECTED)
		return;
	if (at == r->rejected_count)
		r->rejected_count++;
	copy_path(r->rejected[at].path, path);
	r->rejected[at].until = until;
	r->rejected[at].error = error;
}

/* Lets the open device go and looks for another one soon. */
static void drop(struct gps_gpd_receiver *r, double now, double aside)
{
	char path[GPS_GPD_DEVICE_PATH];

	copy_path(path, r->device.path);
	forget_device(r);
	reject(r, path, now + aside, 0);
	r->scan = now;
}

/* Sets the line of fd to a rate, eight bits, no parity, nothing changed on
 * the way: 0 or an errno value. */
static int set_rate(int fd, uint32_t baud)
{
	struct termios line;
	speed_t speed = B9600;

	for (size_t i = 0; i < COUNT(speeds); i++)
		if (speeds[i].baud == baud)
			speed = speeds[i].speed;
	if (tcgetattr(fd, &line) < 0)
		return errno;
	cfmakeraw(&line);
	line.c_cflag |= (tcflag_t)(CLOCAL | CREAD);
	line.c_cflag &= ~(tcflag_t)CRTSCTS;
	line.c_cc[VMIN] = 1;
	line.c_cc[VTIME] = 0;
	if (cfsetispeed(&line, speed) < 0 || cfsetospeed(&line, speed) < 0 ||
	    tcsetattr(fd, TCSANOW, &line) < 0)
		return errno;
	/* What was received at another rate is noise. */
	tcflush(fd, TCIFLUSH);
	return 0;
}

static uint32_t rate_of(const struct gps_gpd_receiver *r)
{
	return r->forced_baud ? r->forced_baud : probed[r->rate];
}

/* Opens a device, read only, and listens to it at the first rate: 0 or an
 * errno value. */
static int listen_to(struct gps_gpd_receiver *r, const char *path, double now)
{
	int fd = open(path, O_RDONLY | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
	int error;

	if (fd < 0)
		return errno;
	r->rate = 0;
	error = isatty(fd) ? set_rate(fd, rate_of(r)) : ENOTTY;
	if (error) {
		close(fd);
		return error;
	}
	r->fd = fd;
	memset(&r->device, 0, sizeof(r->device));
	r->device.state = GPS_GPD_DEVICE_PROBING;
	r->device.baud = rate_of(r);
	copy_path(r->device.path, path);
	r->deadline = now + r->probe;
	r->length = 0;
	r->overflow = false;
	return 0;
}

static int by_name(const void *a, const void *b)
{
	return strcmp(a, b);
}

/* The devices that may be a receiver, in the order of their names. */
static size_t candidates(const struct gps_gpd_receiver *r,
			 char paths[][GPS_GPD_DEVICE_PATH])
{
	struct dirent *entry;
	size_t count = 0;
	DIR *dir;

	if (r->forced[0]) {
		copy_path(paths[0], r->forced);
		return 1;
	}
	dir = opendir(r->directory);
	if (!dir)
		return 0;
	for (entry = readdir(dir); entry && count < CANDIDATES;
	     entry = readdir(dir)) {
		int n;

		if (!candidate_name(entry->d_name))
			continue;
		n = snprintf(paths[count], GPS_GPD_DEVICE_PATH, "%s/%s",
			     r->directory, entry->d_name);
		if (n > 0 && n < GPS_GPD_DEVICE_PATH)
			count++;
	}
	closedir(dir);
	qsort(paths, count, GPS_GPD_DEVICE_PATH, by_name);
	return count;
}

/* Forgets the devices set aside whose time has come, and those that are
 * gone: plugged in again, a device is listened to at once. */
static void prune(struct gps_gpd_receiver *r, double now,
		  char paths[][GPS_GPD_DEVICE_PATH], size_t count)
{
	size_t kept = 0;

	for (size_t i = 0; i < r->rejected_count; i++) {
		bool there = false;

		for (size_t j = 0; j < count && !there; j++)
			there = !strcmp(r->rejected[i].path, paths[j]);
		if (!there || r->rejected[i].until <= now)
			continue;
		if (kept != i)
			r->rejected[kept] = r->rejected[i];
		kept++;
	}
	r->rejected_count = kept;
}

static bool rejected(const struct gps_gpd_receiver *r, const char *path)
{
	for (size_t i = 0; i < r->rejected_count; i++)
		if (!strcmp(r->rejected[i].path, path))
			return true;
	return false;
}

/* Opens the first device that can be; the clients are told of the first
 * that cannot. */
static void scan(struct gps_gpd_receiver *r, double now)
{
	static char paths[CANDIDATES][GPS_GPD_DEVICE_PATH];
	size_t count = candidates(r, paths);

	r->scan = now + r->rescan;
	prune(r, now, paths, count);
	for (size_t i = 0; i < count; i++) {
		int error;

		if (rejected(r, paths[i]))
			continue;
		error = listen_to(r, paths[i], now);
		if (!error)
			return;
		reject(r, paths[i], now + r->rescan, error);
	}
	memset(&r->device, 0, sizeof(r->device));
	for (size_t i = 0; i < r->rejected_count; i++) {
		if (!r->rejected[i].error)
			continue;
		r->device.error = r->rejected[i].error;
		copy_path(r->device.path, r->rejected[i].path);
		break;
	}
}

/* A whole line was read from the device. */
static void sentence(struct gps_gpd_receiver *r, double now)
{
	r->line[r->length] = '\0';
	if (!gps_gpd_nmea_feed(&r->nmea, r->line))
		return;
	/* A device that writes a sentence is a receiver. */
	r->device.state = GPS_GPD_DEVICE_READING;
	r->deadline = now + r->silence;
}

static void bytes(struct gps_gpd_receiver *r, const char *data, size_t size,
		  double now)
{
	for (size_t i = 0; i < size; i++) {
		char c = data[i];

		if (c == '\r' || c == '\n') {
			if (r->length && !r->overflow)
				sentence(r, now);
			r->length = 0;
			r->overflow = false;
		} else if (c == '$') {
			/* A sentence starts here, whatever came before. */
			r->line[0] = c;
			r->length = 1;
			r->overflow = false;
		} else if (r->length < GPS_GPD_NMEA_MAX + 2) {
			r->line[r->length++] = c;
		} else {
			r->overflow = true;
		}
	}
}

/* Reads what the device wrote; one that is gone is let go. */
static void read_device(struct gps_gpd_receiver *r, double now)
{
	char data[4096];

	for (int turn = 0; turn < 16; turn++) {
		ssize_t n = read(r->fd, data, sizeof(data));

		if (n > 0) {
			bytes(r, data, (size_t)n, now);
			continue;
		}
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
			return;
		/* The end of the file, or an error: unplugged. */
		drop(r, now, r->rescan);
		return;
	}
}

/* The time given to the device is over. */
static void expire(struct gps_gpd_receiver *r, double now)
{
	if (r->device.state == GPS_GPD_DEVICE_READING) {
		/* A receiver that says nothing any more. */
		drop(r, now, r->rescan);
		return;
	}
	if (!r->forced_baud && r->rate + 1 < COUNT(probed)) {
		r->rate++;
		if (set_rate(r->fd, rate_of(r)) == 0) {
			r->device.baud = rate_of(r);
			r->deadline = now + r->probe;
			r->length = 0;
			r->overflow = false;
			return;
		}
	}
	/* No sentence at any rate: this is no receiver. */
	drop(r, now, r->retry);
}

/* Whether something happened to a device of the directory. */
static bool watched(struct gps_gpd_receiver *r)
{
	char data[4096]
	    __attribute__((aligned(__alignof__(struct inotify_event))));
	const char *name = NULL;
	char directory[GPS_GPD_DEVICE_PATH];
	bool happened = false;
	ssize_t n;

	if (r->watch < 0)
		return false;
	if (r->forced[0])
		forced_parts(r, directory, sizeof(directory), &name);
	while ((n = read(r->watch, data, sizeof(data))) > 0) {
		for (char *p = data; p < data + n;) {
			const struct inotify_event *event =
			    (const struct inotify_event *)p;

			if (event->len && (name ? !strcmp(event->name, name)
						: candidate_name(event->name)))
				happened = true;
			p += sizeof(*event) + event->len;
		}
	}
	return happened;
}

void gps_gpd_receiver_step(struct gps_gpd_receiver *r, double now)
{
	if (watched(r)) {
		size_t kept = 0;

		/* What could not be opened may be now: its node was made,
		 * or given to its group. */
		for (size_t i = 0; i < r->rejected_count; i++)
			if (!r->rejected[i].error)
				r->rejected[kept++] = r->rejected[i];
		r->rejected_count = kept;
		r->scan = now;
	}
	if (r->fd >= 0)
		read_device(r, now);
	if (r->fd >= 0 && now >= r->deadline)
		expire(r, now);
	if (r->fd < 0 && now >= r->scan)
		scan(r, now);
}

int gps_gpd_receiver_wait(const struct gps_gpd_receiver *r, double now)
{
	double left = (r->fd >= 0 ? r->deadline : r->scan) - now;

	if (left <= 0)
		return 0;
	return left > 60 ? 60000 : (int)ceil(left * 1000);
}
