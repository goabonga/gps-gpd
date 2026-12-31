/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_CLIENT_H
#define GPS_GPD_CLIENT_H

#include "snapshot.h"

/*
 * Asks the daemon listening on the socket at path for its latest snapshot.
 * Returns 0, or an errno value: ENOENT or ECONNREFUSED when no daemon
 * listens there, EPROTONOSUPPORT for a daemon of another protocol version,
 * EPROTO for an answer that cannot be read.
 */
int gps_gpd_client_fetch(const char *path, struct gps_gpd_snapshot *out);

#endif /* GPS_GPD_CLIENT_H */
