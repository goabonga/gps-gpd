/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "fixture.h"
#include "wire.h"

#include <errno.h>
#include <sys/socket.h>

static void test_values(void)
{
	struct gps_gpd_wire w;
	struct gps_gpd_reader r;
	char text[8];

	gps_gpd_wire_init(&w);
	gps_gpd_put_u32(&w, 0x01020304);
	gps_gpd_put_u64(&w, 0x1122334455667788ULL);
	gps_gpd_put_f64(&w, 2.5);
	gps_gpd_put_f64(&w, NAN);
	gps_gpd_put_str(&w, "hello");
	gps_gpd_put_bytes(&w, "xyz", 3);
	CHECK(!w.failed);
	/* Integers are big-endian whatever the machine. */
	CHECK(w.data[0] == 1 && w.data[3] == 4 && w.data[4] == 0x11);

	gps_gpd_reader_init(&r, w.data, w.size);
	CHECK(gps_gpd_get_u32(&r) == 0x01020304);
	CHECK(gps_gpd_get_u64(&r) == 0x1122334455667788ULL);
	CHECK(gps_gpd_get_f64(&r) == 2.5);
	CHECK(isnan(gps_gpd_get_f64(&r)));
	/* A string longer than the room given is cut, not overflowed. */
	gps_gpd_get_str(&r, text, 4);
	CHECK(strcmp(text, "hel") == 0);
	CHECK(!r.failed && r.left == 3);
	CHECK(memcmp(r.p, "xyz", 3) == 0);
	gps_gpd_wire_free(&w);
}

static void test_underflow(void)
{
	static const uint8_t data[] = {0, 0, 0, 9, 'a'};
	struct gps_gpd_reader r;
	char text[8];

	gps_gpd_reader_init(&r, data, sizeof(data));
	gps_gpd_get_str(&r, text, sizeof(text));
	/* The length announces more than there is. */
	CHECK(r.failed);
	CHECK(text[0] == '\0');
	/* Once failed, everything reads as zero. */
	CHECK(gps_gpd_get_u32(&r) == 0);

	gps_gpd_reader_init(&r, data, 3);
	CHECK(gps_gpd_get_u32(&r) == 0 && r.failed);
}

static void test_sections(void)
{
	struct gps_gpd_wire w;
	struct gps_gpd_reader r, sub;
	uint32_t tag;
	size_t mark;

	gps_gpd_wire_init(&w);
	mark = gps_gpd_wire_begin(&w, 7);
	gps_gpd_put_u32(&w, 42);
	gps_gpd_wire_end(&w, mark);
	mark = gps_gpd_wire_begin(&w, 8);
	gps_gpd_wire_end(&w, mark);

	gps_gpd_reader_init(&r, w.data, w.size);
	CHECK(gps_gpd_get_section(&r, &tag, &sub));
	CHECK(tag == 7 && sub.left == 4 && gps_gpd_get_u32(&sub) == 42);
	CHECK(gps_gpd_get_section(&r, &tag, &sub));
	CHECK(tag == 8 && sub.left == 0);
	CHECK(!gps_gpd_get_section(&r, &tag, &sub));

	/* A section longer than what remains is damaged. */
	w.data[7] = 99;
	gps_gpd_reader_init(&r, w.data, w.size);
	CHECK(!gps_gpd_get_section(&r, &tag, &sub) && r.failed);
	gps_gpd_wire_free(&w);
}

static void test_header(void)
{
	uint8_t h[GPS_GPD_FRAME_HEADER];
	uint32_t length, version;
	int type;

	gps_gpd_frame_header_pack(h, GPS_GPD_FRAME_SNAPSHOT, 1234);
	CHECK(gps_gpd_frame_header_unpack(h, &type, &length, &version) == 0);
	CHECK(type == GPS_GPD_FRAME_SNAPSHOT && length == 1234);
	CHECK(version == GPS_GPD_PROTOCOL_VERSION);

	h[0] ^= 0xffU;
	CHECK(gps_gpd_frame_header_unpack(h, &type, &length, &version) ==
	      EPROTO);
	h[0] ^= 0xffU;

	/* A newer protocol is reported with its version. */
	h[7] = GPS_GPD_PROTOCOL_VERSION + 1U;
	CHECK(gps_gpd_frame_header_unpack(h, &type, &length, &version) ==
	      EPROTONOSUPPORT);
	CHECK(version == GPS_GPD_PROTOCOL_VERSION + 1);
	h[7] = GPS_GPD_PROTOCOL_VERSION;

	gps_gpd_frame_header_pack(h, GPS_GPD_FRAME_SNAPSHOT,
				  GPS_GPD_FRAME_MAX + 1);
	CHECK(gps_gpd_frame_header_unpack(h, &type, &length, &version) ==
	      EMSGSIZE);
}

static void test_frames(void)
{
	int fds[2];
	struct gps_gpd_wire payload;
	uint8_t header[GPS_GPD_FRAME_HEADER];
	int type;

	CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
	CHECK(gps_gpd_frame_send(fds[0], GPS_GPD_FRAME_SNAPSHOT, "abc", 3) ==
	      0);
	CHECK(gps_gpd_frame_send(fds[0], GPS_GPD_FRAME_SNAPSHOT_REQUEST, NULL,
				 0) == 0);
	gps_gpd_wire_init(&payload);
	CHECK(gps_gpd_frame_recv(fds[1], &type, &payload) == 0);
	CHECK(type == GPS_GPD_FRAME_SNAPSHOT && payload.size == 3);
	CHECK(memcmp(payload.data, "abc", 3) == 0);
	gps_gpd_wire_free(&payload);
	gps_gpd_wire_init(&payload);
	CHECK(gps_gpd_frame_recv(fds[1], &type, &payload) == 0);
	CHECK(type == GPS_GPD_FRAME_SNAPSHOT_REQUEST && payload.size == 0);
	gps_gpd_wire_free(&payload);

	/* The peer went away in the middle of a frame: a header announcing
	 * ten bytes, three of them, then nothing. */
	gps_gpd_frame_header_pack(header, GPS_GPD_FRAME_SNAPSHOT, 10);
	CHECK(write(fds[0], header, sizeof(header)) == sizeof(header));
	CHECK(write(fds[0], "abc", 3) == 3);
	CHECK(shutdown(fds[0], SHUT_WR) == 0);
	gps_gpd_wire_init(&payload);
	CHECK(gps_gpd_frame_recv(fds[1], &type, &payload) == ECONNRESET);
	gps_gpd_wire_free(&payload);
	close(fds[0]);
	close(fds[1]);
}

int main(void)
{
	test_values();
	test_underflow();
	test_sections();
	test_header();
	test_frames();
	if (failures)
		return 1;
	puts("wire tests passed");
	return 0;
}
