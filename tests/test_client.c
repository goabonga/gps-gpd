/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "client.h"
#include "daemon.h"
#include "fixture.h"
#include "server.h"

#include <errno.h>
#include <sys/wait.h>

/* Runs the client in a process of its own and returns its exit status:
 * 0 when it received a snapshot taken at time. */
static int run_client(const char *path, double time)
{
	pid_t child = fork();
	int status;

	if (child == 0) {
		struct gps_gpd_snapshot got;
		int error = gps_gpd_client_fetch(path, &got);

		_exit(error ? error : got.time == time ? 0 : 1);
	}
	if (waitpid(child, &status, 0) != child || !WIFEXITED(status))
		return -1;
	return WEXITSTATUS(status);
}

static void test_fetch(void)
{
	struct gps_gpd_server server;
	struct gps_gpd_snapshot snapshot = {.time = 1234.5};
	struct gps_gpd_daemon daemon;
	char path[4096];
	pid_t pid;
	int served;

	snprintf(path, sizeof(path), "%s/gps-daemon.sock", fixture_root);
	CHECK(gps_gpd_server_open(&server, path, 0600) == 0);
	gps_gpd_daemon_init(&daemon);
	gps_gpd_snapshot_encode(&daemon.snapshot, &snapshot);

	pid = fork();
	if (pid == 0)
		_exit(run_client(path, 1234.5));
	served =
	    gps_gpd_server_serve(&server, 5000, gps_gpd_daemon_handle, &daemon);
	CHECK(served == 1);
	{
		int status;

		CHECK(waitpid(pid, &status, 0) == pid);
		CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	}
	gps_gpd_daemon_free(&daemon);
	gps_gpd_server_close(&server);
}

static void test_no_daemon(void)
{
	struct gps_gpd_snapshot snapshot;
	char path[4096];

	snprintf(path, sizeof(path), "%s/none.sock", fixture_root);
	CHECK(gps_gpd_client_fetch(path, &snapshot) == ENOENT);
	CHECK(gps_gpd_client_fetch("/proc/gps-daemon.sock", &snapshot) != 0);
	{
		char too_long[300];

		memset(too_long, 'a', sizeof(too_long) - 1);
		too_long[sizeof(too_long) - 1] = '\0';
		CHECK(gps_gpd_client_fetch(too_long, &snapshot) ==
		      ENAMETOOLONG);
	}
}

int main(void)
{
	fixture_init();
	test_fetch();
	test_no_daemon();
	fixture_free();
	if (failures)
		return 1;
	puts("client tests passed");
	return 0;
}
