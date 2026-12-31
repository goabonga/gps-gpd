/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#ifndef GPS_GPD_WIRE_H
#define GPS_GPD_WIRE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * What gps and gps-daemon say to one another. A message is a frame: a
 * header of four big-endian words (magic, protocol version, type, payload
 * length) and the payload. Integers are big-endian, floating point numbers
 * their IEEE 754 bits as a 64-bit integer, strings a length and their bytes,
 * so that machines of any kind can talk. Payloads are made of sections (tag,
 * length, contents): a reader skips the tags it does not know.
 */
#define GPS_GPD_PROTOCOL_VERSION 1
#define GPS_GPD_FRAME_MAGIC 0x47474431UL /* "GGD1" */
#define GPS_GPD_FRAME_HEADER 16
#define GPS_GPD_FRAME_MAX 65536UL

enum gps_gpd_frame_type {
	/* The client asks for the latest snapshot; no payload. */
	GPS_GPD_FRAME_SNAPSHOT_REQUEST = 1,
	/* The daemon answers with the snapshot. */
	GPS_GPD_FRAME_SNAPSHOT = 2,
};

/* A buffer being written. Once an allocation failed, failed stays set. */
struct gps_gpd_wire {
	uint8_t *data;
	size_t size, capacity;
	bool failed;
};

void gps_gpd_wire_init(struct gps_gpd_wire *w);
void gps_gpd_wire_free(struct gps_gpd_wire *w);
void gps_gpd_wire_clear(struct gps_gpd_wire *w);

void gps_gpd_put_u32(struct gps_gpd_wire *w, uint32_t value);
void gps_gpd_put_u64(struct gps_gpd_wire *w, uint64_t value);
void gps_gpd_put_f64(struct gps_gpd_wire *w, double value);
void gps_gpd_put_str(struct gps_gpd_wire *w, const char *text);
/* Appends bytes as they are. */
void gps_gpd_put_bytes(struct gps_gpd_wire *w, const void *data, size_t size);

/*
 * Starts a section and returns its mark; gps_gpd_wire_end() with that mark
 * writes the length of what was put in between.
 */
size_t gps_gpd_wire_begin(struct gps_gpd_wire *w, uint32_t tag);
void gps_gpd_wire_end(struct gps_gpd_wire *w, size_t mark);

/* A buffer being read. Reading past its end sets failed and returns zero. */
struct gps_gpd_reader {
	const uint8_t *p;
	size_t left;
	bool failed;
};

void gps_gpd_reader_init(struct gps_gpd_reader *r, const void *data,
			 size_t size);

uint32_t gps_gpd_get_u32(struct gps_gpd_reader *r);
uint64_t gps_gpd_get_u64(struct gps_gpd_reader *r);
double gps_gpd_get_f64(struct gps_gpd_reader *r);
/* Copies at most size - 1 bytes; the rest of a longer string is skipped. */
void gps_gpd_get_str(struct gps_gpd_reader *r, char *out, size_t size);

/*
 * Reads the next section: its tag, and a reader over its contents. Returns
 * false at the end of r, or, with r.failed set, when the section is longer
 * than what remains.
 */
bool gps_gpd_get_section(struct gps_gpd_reader *r, uint32_t *tag,
			 struct gps_gpd_reader *sub);

void gps_gpd_frame_header_pack(uint8_t out[GPS_GPD_FRAME_HEADER], int type,
			       uint32_t length);

/*
 * Checks a header: 0, EPROTO for a bad magic, EPROTONOSUPPORT for another
 * protocol version (given back in version), EMSGSIZE for a payload over
 * GPS_GPD_FRAME_MAX.
 */
int gps_gpd_frame_header_unpack(const uint8_t in[GPS_GPD_FRAME_HEADER],
				int *type, uint32_t *length, uint32_t *version);

/* Writes a frame to fd. Returns 0 or an errno value. */
int gps_gpd_frame_send(int fd, int type, const void *payload, size_t length);

/*
 * Reads a frame from fd into payload (which must be initialised). Returns 0
 * or an errno value, as gps_gpd_frame_header_unpack() does, or ECONNRESET
 * when the peer closed before the end of the frame.
 */
int gps_gpd_frame_recv(int fd, int *type, struct gps_gpd_wire *payload);

#endif /* GPS_GPD_WIRE_H */
