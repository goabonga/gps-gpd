/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "client.h"

#include "socket.h"
#include "wire.h"

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

/* A daemon that does not answer within this is considered stuck. */
#define DAEMON_TIMEOUT_S 3

static int connect_to(const char *path)
{
	struct sockaddr_un address;
	struct timeval timeout = {.tv_sec = DAEMON_TIMEOUT_S};
	int fd;

	if (gps_gpd_unix_address(&address, path))
		return -ENAMETOOLONG;
	fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return -errno;
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
	setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
	if (connect(fd, (const struct sockaddr *)&address, sizeof(address)) <
	    0) {
		int error = errno;

		close(fd);
		return -error;
	}
	return fd;
}

/*
 * Sends one request to the daemon at path and reads its answer, which must
 * be of the type expected.
 */
static int exchange(const char *path, int type,
		    const struct gps_gpd_wire *request, int expected,
		    struct gps_gpd_wire *answer)
{
	int fd = connect_to(path);
	int got, error;

	if (fd < 0)
		return -fd;
	error = gps_gpd_frame_send(fd, type, request->data, request->size);
	if (!error)
		error = gps_gpd_frame_recv(fd, &got, answer);
	close(fd);
	if (!error && got != expected)
		error = EPROTO;
	return error;
}

int gps_gpd_client_fetch(const char *path, struct gps_gpd_snapshot *out)
{
	struct gps_gpd_wire request, answer;
	int error;

	memset(out, 0, sizeof(*out));
	gps_gpd_wire_init(&request);
	gps_gpd_wire_init(&answer);
	error = exchange(path, GPS_GPD_FRAME_SNAPSHOT_REQUEST, &request,
			 GPS_GPD_FRAME_SNAPSHOT, &answer);
	if (!error && !gps_gpd_snapshot_decode(out, answer.data, answer.size))
		error = EPROTO;
	gps_gpd_wire_free(&request);
	gps_gpd_wire_free(&answer);
	return error;
}
