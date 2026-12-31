/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_DAEMON_H
#define GPS_GPD_DAEMON_H

#include "wire.h"

/* What gps-daemon knows and answers the clients with. */
struct gps_gpd_daemon {
	/* The latest snapshot, encoded. */
	struct gps_gpd_wire snapshot;
};

void gps_gpd_daemon_init(struct gps_gpd_daemon *daemon);
void gps_gpd_daemon_free(struct gps_gpd_daemon *daemon);

/* The gps_gpd_handler of gps_gpd_server_serve() for a struct
 * gps_gpd_daemon. */
int gps_gpd_daemon_handle(void *context, int type,
			  struct gps_gpd_reader *request,
			  struct gps_gpd_wire *answer);

#endif /* GPS_GPD_DAEMON_H */
