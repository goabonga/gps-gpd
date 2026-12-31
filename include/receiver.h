/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_RECEIVER_H
#define GPS_GPD_RECEIVER_H

#include "nmea.h"
#include "snapshot.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Where the serial devices are when nothing else is given. */
#define GPS_GPD_RECEIVER_DIRECTORY "/dev"
/* The devices set aside at one time. */
#define GPS_GPD_RECEIVER_REJECTED 16

/*
 * Finds a GPS receiver among the serial devices and reads it. The devices
 * of USB receivers (ttyUSB*, ttyACM*) of a directory are opened one after
 * the other and listened to at the usual rates: the first that writes a
 * whole NMEA sentence is the receiver. The directory is watched, so that a
 * receiver plugged in later is found at once; one that is unplugged, or
 * that stays silent, is let go and looked for again. A device and a rate
 * can be named instead.
 *
 * Nothing here blocks: gps_gpd_receiver_step() does what is due, and the
 * caller waits on fd and watch for at most gps_gpd_receiver_wait().
 */
struct gps_gpd_receiver {
	char directory[GPS_GPD_DEVICE_PATH];
	/* The only device to open, or empty; the only rate to listen at, or
	 * 0. */
	char forced[GPS_GPD_DEVICE_PATH];
	uint32_t forced_baud;
	/* Seconds: a rate is listened to for probe, a receiver may stay
	 * silent for silence, the directory is read again every rescan and
	 * a device that is no receiver is left alone for retry. */
	double probe, silence, rescan, retry;
	/* The watch of the directory and the open device, -1 without. */
	int watch, fd;
	/* What the clients are told of the device. */
	struct gps_gpd_device device;
	/* What the receiver said; empty unless the device is read. */
	struct gps_gpd_nmea nmea;
	/* private */
	size_t rate;
	double deadline, scan;
	char line[GPS_GPD_NMEA_MAX + 4];
	size_t length;
	bool overflow;
	struct {
		char path[GPS_GPD_DEVICE_PATH];
		double until;
		int error; /* 0 for a device that is no receiver */
	} rejected[GPS_GPD_RECEIVER_REJECTED];
	size_t rejected_count;
};

/*
 * Looks for a receiver in directory, or reads device alone when it is not
 * NULL, at the rate baud alone when it is not 0.
 */
void gps_gpd_receiver_init(struct gps_gpd_receiver *receiver,
			   const char *directory, const char *device,
			   uint32_t baud);
void gps_gpd_receiver_close(struct gps_gpd_receiver *receiver);

/* Does what is due at now, on the monotonic clock in seconds. */
void gps_gpd_receiver_step(struct gps_gpd_receiver *receiver, double now);

/* The milliseconds after which gps_gpd_receiver_step() has something to
 * do, were nothing to happen on fd and watch. */
int gps_gpd_receiver_wait(const struct gps_gpd_receiver *receiver, double now);

/* Reads a rate a serial line can have, from 4800 to 921600 bits per second;
 * false for anything else. */
bool gps_gpd_parse_baud(const char *text, uint32_t *baud);

#endif /* GPS_GPD_RECEIVER_H */
