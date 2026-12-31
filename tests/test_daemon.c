/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "daemon.h"
#include "fixture.h"
#include "server.h"
#include "socket.h"

#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>

static void test_default(void)
{
	unsetenv("GPS_GPD_SOCKET");
	CHECK(strcmp(gps_gpd_socket_default(),
		     "/run/gps-gpd/gps-daemon.sock") == 0);
	setenv("GPS_GPD_SOCKET", "/tmp/elsewhere.sock", 1);
	CHECK(strcmp(gps_gpd_socket_default(), "/tmp/elsewhere.sock") == 0);
	setenv("GPS_GPD_SOCKET", "", 1);
	CHECK(strcmp(gps_gpd_socket_default(), GPS_GPD_SOCKET_DEFAULT) == 0);
	unsetenv("GPS_GPD_SOCKET");
}

/* The answer of the daemon to a frame of a type, read from a socket pair. */
static void test_handle(void)
{
	struct gps_gpd_daemon daemon;
	struct gps_gpd_wire answer;
	struct gps_gpd_reader request;

	gps_gpd_daemon_init(&daemon);
	gps_gpd_put_str(&daemon.snapshot, "snapshot");
	gps_gpd_wire_init(&answer);
	gps_gpd_reader_init(&request, "", 0);
	CHECK(gps_gpd_daemon_handle(&daemon, GPS_GPD_FRAME_SNAPSHOT_REQUEST,
				    &request,
				    &answer) == GPS_GPD_FRAME_SNAPSHOT);
	CHECK(answer.size == daemon.snapshot.size);
	CHECK(memcmp(answer.data, daemon.snapshot.data, answer.size) == 0);
	/* Anything else gets no answer. */
	gps_gpd_wire_clear(&answer);
	CHECK(gps_gpd_daemon_handle(&daemon, 99, &request, &answer) == 0);
	CHECK(answer.size == 0);
	gps_gpd_wire_free(&answer);
	gps_gpd_daemon_free(&daemon);
}

static void test_timeout(void)
{
	struct gps_gpd_server server;
	struct gps_gpd_daemon daemon;
	char path[4096];

	snprintf(path, sizeof(path), "%s/quiet.sock", fixture_root);
	CHECK(gps_gpd_server_open(&server, path, 0600) == 0);
	gps_gpd_daemon_init(&daemon);
	/* Nobody asks: the wait times out. */
	CHECK(gps_gpd_server_serve(&server, 10, gps_gpd_daemon_handle,
				   &daemon) == 0);
	gps_gpd_daemon_free(&daemon);
	gps_gpd_server_close(&server);
	/* The socket file goes with the server. */
	CHECK(access(path, F_OK) != 0);
}

static void test_stale_socket(void)
{
	struct gps_gpd_server first, second;
	char path[4096];

	/* A socket file left by a daemon that is gone is replaced... */
	snprintf(path, sizeof(path), "%s/stale.sock", fixture_root);
	CHECK(gps_gpd_server_open(&first, path, 0600) == 0);
	close(first.fd);
	CHECK(gps_gpd_server_open(&second, path, 0600) == 0);
	gps_gpd_server_close(&second);

	/* ...but nothing else is. */
	fixture_put("regular", "x");
	snprintf(path, sizeof(path), "%s/regular", fixture_root);
	CHECK(gps_gpd_server_open(&second, path, 0600) == EADDRINUSE);
}

static void test_bad_client(void)
{
	struct gps_gpd_server server;
	struct sockaddr_un address;
	struct gps_gpd_daemon empty;
	char path[4096];
	int fd;

	gps_gpd_daemon_init(&empty);
	snprintf(path, sizeof(path), "%s/bad.sock", fixture_root);
	CHECK(gps_gpd_server_open(&server, path, 0600) == 0);
	/* A client that sends noise is dropped, and the next one served. */
	CHECK(gps_gpd_unix_address(&address, path) == 0);
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	CHECK(fd >= 0);
	if (fd >= 0) {
		CHECK(connect(fd, (const struct sockaddr *)&address,
			      sizeof(address)) == 0);
		CHECK(write(fd, "garbage garbage garbage garbage", 32) == 32);
		CHECK(gps_gpd_server_serve(&server, 1000, gps_gpd_daemon_handle,
					   &empty) == 1);
		close(fd);
	}
	gps_gpd_daemon_free(&empty);
	gps_gpd_server_close(&server);
}

int main(void)
{
	fixture_init();
	test_default();
	test_handle();
	test_timeout();
	test_stale_socket();
	test_bad_client();
	fixture_free();
	if (failures)
		return 1;
	puts("daemon tests passed");
	return 0;
}
