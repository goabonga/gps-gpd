/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_SOCKET_H
#define GPS_GPD_SOCKET_H

#include <sys/socket.h>
#include <sys/un.h>

/* The socket of gps-daemon when nothing else is given. */
#define GPS_GPD_SOCKET_DEFAULT "/run/gps-gpd/gps-daemon.sock"

/* GPS_GPD_SOCKET if set, else GPS_GPD_SOCKET_DEFAULT. */
const char *gps_gpd_socket_default(void);

/* Fills in the address of the Unix socket at path: 0 or ENAMETOOLONG. */
int gps_gpd_unix_address(struct sockaddr_un *address, const char *path);

#endif /* GPS_GPD_SOCKET_H */
