/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_SERVER_H
#define GPS_GPD_SERVER_H

#include <stddef.h>
#include <sys/stat.h>

struct gps_gpd_server {
	int fd;
	char path[108];
};

/*
 * Listens on the Unix socket at path, replacing a socket file left by a
 * daemon that is gone, with the permissions mode. Returns 0 or an errno
 * value.
 */
int gps_gpd_server_open(struct gps_gpd_server *server, const char *path,
			mode_t mode);

/*
 * Answers one request: the type of the frame received, a reader over its
 * payload and the payload of the answer to fill. Returns the type of the
 * answer, or 0 to send none.
 */
struct gps_gpd_wire;
struct gps_gpd_reader;
typedef int (*gps_gpd_handler)(void *context, int type,
			       struct gps_gpd_reader *request,
			       struct gps_gpd_wire *answer);

/*
 * Waits up to timeout_ms for a client and answers its request with the
 * handler. Returns 1 when a client was served (or dropped for a damaged
 * request), 0 on timeout, or a negative errno value.
 */
int gps_gpd_server_serve(struct gps_gpd_server *server, int timeout_ms,
			 gps_gpd_handler handler, void *context);

/* Stops listening and removes the socket file. */
void gps_gpd_server_close(struct gps_gpd_server *server);

#endif /* GPS_GPD_SERVER_H */
