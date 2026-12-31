/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "daemon.h"

#include <string.h>

void gps_gpd_daemon_init(struct gps_gpd_daemon *daemon)
{
	memset(daemon, 0, sizeof(*daemon));
	gps_gpd_wire_init(&daemon->snapshot);
}

void gps_gpd_daemon_free(struct gps_gpd_daemon *daemon)
{
	gps_gpd_wire_free(&daemon->snapshot);
	memset(daemon, 0, sizeof(*daemon));
}

int gps_gpd_daemon_handle(void *context, int type,
			  struct gps_gpd_reader *request,
			  struct gps_gpd_wire *answer)
{
	const struct gps_gpd_daemon *daemon = context;

	(void)request;
	if (type != GPS_GPD_FRAME_SNAPSHOT_REQUEST)
		return 0;
	gps_gpd_put_bytes(answer, daemon->snapshot.data, daemon->snapshot.size);
	return GPS_GPD_FRAME_SNAPSHOT;
}
