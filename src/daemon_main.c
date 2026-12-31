/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "daemon.h"
#include "gps-gpd.h"
#include "receiver.h"
#include "server.h"
#include "snapshot.h"
#include "socket.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define USAGE                                                                  \
	"Usage: gps-daemon [--socket PATH] [--device PATH] [--baud RATE] "     \
	"[--scan DIRECTORY]\n"                                                 \
	"       gps-daemon --help | --version\n"

static volatile sig_atomic_t stop;

static void on_signal(int number)
{
	(void)number;
	stop = 1;
}

static double clock_seconds(clockid_t clock)
{
	struct timespec ts;

	clock_gettime(clock, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* Says on the standard error what changed for the device since before. */
static void report(const struct gps_gpd_device *before,
		   const struct gps_gpd_device *now)
{
	if (before->state == now->state && before->error == now->error &&
	    !strcmp(before->path, now->path))
		return;
	if (now->state == GPS_GPD_DEVICE_READING)
		fprintf(stderr, "gps-daemon: reading %s at %lu baud\n",
			now->path, (unsigned long)now->baud);
	else if (before->state == GPS_GPD_DEVICE_READING)
		fprintf(stderr, "gps-daemon: lost %s\n", before->path);
	if (now->state == GPS_GPD_DEVICE_NONE && now->error &&
	    (before->error != now->error ||
	     strcmp(before->path, now->path) != 0))
		fprintf(stderr, "gps-daemon: cannot open %s: %s%s\n", now->path,
			strerror(now->error),
			now->error == EACCES
			    ? " (the daemon must be in the group of the device)"
			    : "");
}

/* What the clients are told now. */
static void describe(const struct gps_gpd_receiver *receiver,
		     struct gps_gpd_wire *out)
{
	struct gps_gpd_snapshot snapshot = {.time =
						clock_seconds(CLOCK_REALTIME),
					    .has_device = true,
					    .device = receiver->device};

	if (receiver->device.state == GPS_GPD_DEVICE_READING) {
		snapshot.has_fix = true;
		snapshot.fix = receiver->nmea.fix;
	}
	gps_gpd_wire_clear(out);
	gps_gpd_snapshot_encode(out, &snapshot);
}

/* Looks for the receiver, reads it and answers the clients, each when
 * there is something to do. */
static int run(const char *socket, const char *directory, const char *device,
	       uint32_t baud)
{
	static struct gps_gpd_receiver receiver;
	struct gps_gpd_server server;
	struct gps_gpd_daemon daemon;
	int error = gps_gpd_server_open(&server, socket, 0660);

	if (error) {
		fprintf(stderr, "gps-daemon: cannot listen on %s: %s\n", socket,
			strerror(error));
		return 1;
	}
	gps_gpd_receiver_init(&receiver, directory, device, baud);
	gps_gpd_daemon_init(&daemon);
	while (!stop) {
		struct gps_gpd_device before = receiver.device;
		struct pollfd waiting[3] = {
		    {.fd = server.fd, .events = POLLIN},
		    {.fd = receiver.watch, .events = POLLIN},
		};

		gps_gpd_receiver_step(&receiver,
				      clock_seconds(CLOCK_MONOTONIC));
		report(&before, &receiver.device);
		/* A negative descriptor is not waited for. */
		waiting[2] =
		    (struct pollfd){.fd = receiver.fd, .events = POLLIN};
		if (poll(waiting, 3,
			 gps_gpd_receiver_wait(
			     &receiver, clock_seconds(CLOCK_MONOTONIC))) <= 0 ||
		    !waiting[0].revents)
			continue;
		describe(&receiver, &daemon.snapshot);
		if (gps_gpd_server_serve(&server, 0, gps_gpd_daemon_handle,
					 &daemon) < 0)
			break;
	}
	gps_gpd_receiver_close(&receiver);
	gps_gpd_server_close(&server);
	gps_gpd_daemon_free(&daemon);
	return 0;
}

int main(int argc, char **argv)
{
	const char *socket = gps_gpd_socket_default();
	const char *directory = GPS_GPD_RECEIVER_DIRECTORY;
	const char *device = NULL;
	uint32_t baud = 0;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--version") == 0) {
			puts(GPS_GPD_VERSION);
			return 0;
		} else if (strcmp(argv[i], "--help") == 0 ||
			   strcmp(argv[i], "-h") == 0) {
			fputs(
			    USAGE
			    "\nFinds a GPS receiver among the serial devices, "
			    "reads its NMEA sentences and serves its fix to "
			    "gps on a Unix socket.\n",
			    stdout);
			return 0;
		} else if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
			socket = argv[++i];
		} else if (strcmp(argv[i], "--device") == 0 && i + 1 < argc &&
			   argv[i + 1][0] &&
			   strlen(argv[i + 1]) < GPS_GPD_DEVICE_PATH) {
			device = argv[++i];
		} else if (strcmp(argv[i], "--scan") == 0 && i + 1 < argc &&
			   argv[i + 1][0] &&
			   strlen(argv[i + 1]) < GPS_GPD_DEVICE_PATH - 64) {
			directory = argv[++i];
		} else if (strcmp(argv[i], "--baud") == 0 && i + 1 < argc &&
			   gps_gpd_parse_baud(argv[i + 1], &baud)) {
			i++;
		} else {
			fprintf(stderr,
				"gps-daemon: unknown or incomplete "
				"argument: %s\n%s",
				argv[i], USAGE);
			return 2;
		}
	}
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGPIPE, SIG_IGN);
	return run(socket, directory, device, baud);
}
