/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "snapshot.h"

#include <limits.h>
#include <math.h>
#include <string.h>

static void put_device(struct gps_gpd_wire *w, const struct gps_gpd_device *d)
{
	size_t mark = gps_gpd_wire_begin(w, GPS_GPD_SECTION_DEVICE);

	gps_gpd_put_u32(w, d->state);
	gps_gpd_put_u32(w, d->baud);
	gps_gpd_put_u32(w, (uint32_t)d->error);
	gps_gpd_put_str(w, d->path);
	gps_gpd_wire_end(w, mark);
}

static void get_device(struct gps_gpd_reader *r, struct gps_gpd_device *d)
{
	uint32_t error;

	d->state = gps_gpd_get_u32(r);
	d->baud = gps_gpd_get_u32(r);
	error = gps_gpd_get_u32(r);
	gps_gpd_get_str(r, d->path, sizeof(d->path));
	if (d->state > GPS_GPD_DEVICE_READING || error > INT_MAX)
		r->failed = true;
	d->error = (int)error;
}

static void put_fix(struct gps_gpd_wire *w, const struct gps_gpd_fix *f)
{
	size_t mark = gps_gpd_wire_begin(w, GPS_GPD_SECTION_FIX);

	gps_gpd_put_u32(w, f->has);
	gps_gpd_put_u32(w, f->quality);
	gps_gpd_put_u32(w, f->mode);
	gps_gpd_put_u32(w, f->used);
	gps_gpd_put_u32(w, f->view);
	gps_gpd_put_u32(w, f->received);
	gps_gpd_put_u32(w, f->signal);
	gps_gpd_put_f64(w, f->latitude);
	gps_gpd_put_f64(w, f->longitude);
	gps_gpd_put_f64(w, f->altitude);
	gps_gpd_put_f64(w, f->speed);
	gps_gpd_put_f64(w, f->course);
	gps_gpd_put_f64(w, f->time);
	gps_gpd_put_f64(w, f->hdop);
	gps_gpd_put_f64(w, f->vdop);
	gps_gpd_put_f64(w, f->pdop);
	gps_gpd_wire_end(w, mark);
}

static void get_fix(struct gps_gpd_reader *r, struct gps_gpd_fix *f)
{
	f->has = gps_gpd_get_u32(r);
	f->quality = gps_gpd_get_u32(r);
	f->mode = gps_gpd_get_u32(r);
	f->used = gps_gpd_get_u32(r);
	f->view = gps_gpd_get_u32(r);
	f->received = gps_gpd_get_u32(r);
	f->signal = gps_gpd_get_u32(r);
	f->latitude = gps_gpd_get_f64(r);
	f->longitude = gps_gpd_get_f64(r);
	f->altitude = gps_gpd_get_f64(r);
	f->speed = gps_gpd_get_f64(r);
	f->course = gps_gpd_get_f64(r);
	f->time = gps_gpd_get_f64(r);
	f->hdop = gps_gpd_get_f64(r);
	f->vdop = gps_gpd_get_f64(r);
	f->pdop = gps_gpd_get_f64(r);
	/* The numbers are drawn and placed on a map: they must be some. */
	if (!isfinite(f->latitude) || !isfinite(f->longitude) ||
	    !isfinite(f->altitude) || !isfinite(f->speed) ||
	    !isfinite(f->course) || !isfinite(f->time) || !isfinite(f->hdop) ||
	    !isfinite(f->vdop) || !isfinite(f->pdop) ||
	    fabs(f->latitude) > 90 || fabs(f->longitude) > 180)
		r->failed = true;
}

void gps_gpd_snapshot_encode(struct gps_gpd_wire *w,
			     const struct gps_gpd_snapshot *snapshot)
{
	size_t mark = gps_gpd_wire_begin(w, GPS_GPD_SECTION_TIME);

	gps_gpd_put_f64(w, snapshot->time);
	gps_gpd_wire_end(w, mark);
	if (snapshot->has_device)
		put_device(w, &snapshot->device);
	if (snapshot->has_fix)
		put_fix(w, &snapshot->fix);
}

bool gps_gpd_snapshot_decode(struct gps_gpd_snapshot *snapshot,
			     const void *data, size_t size)
{
	struct gps_gpd_reader r, sub;
	uint32_t tag;
	bool ok = true;

	memset(snapshot, 0, sizeof(*snapshot));
	gps_gpd_reader_init(&r, data, size);
	while (ok && gps_gpd_get_section(&r, &tag, &sub)) {
		if (tag == GPS_GPD_SECTION_TIME) {
			snapshot->time = gps_gpd_get_f64(&sub);
		} else if (tag == GPS_GPD_SECTION_DEVICE) {
			get_device(&sub, &snapshot->device);
			snapshot->has_device = !sub.failed;
		} else if (tag == GPS_GPD_SECTION_FIX) {
			get_fix(&sub, &snapshot->fix);
			snapshot->has_fix = !sub.failed;
		}
		ok = !sub.failed;
	}
	if (!ok || r.failed) {
		memset(snapshot, 0, sizeof(*snapshot));
		return false;
	}
	return true;
}
