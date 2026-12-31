/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

/*
 * The receiver against pseudo-terminals standing in for the serial devices:
 * the test holds the master side and writes what a receiver would, a
 * symbolic link in the scratch directory gives the other side the name of a
 * device. The clock is the one the test gives.
 */

#include "fixture.h"
#include "receiver.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>

#define GGA                                                                    \
	"$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*"      \
	"47\r\n"
#define RMC                                                                    \
	"$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A" \
	"\r\n"

/* Plugs a device in under a name: returns the master side. */
static int plug(const char *name)
{
	int master = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);

	if (master < 0 || grantpt(master) < 0 || unlockpt(master) < 0 ||
	    symlink(ptsname(master), fixture_path(name)) < 0) {
		perror("pty");
		exit(2);
	}
	return master;
}

static void unplug(int master, const char *name)
{
	close(master);
	unlink(fixture_path(name));
}

/* Writes on the master side and waits for all of it on the other one. */
static void say(const struct gps_gpd_receiver *r, int master, const char *text)
{
	int before = 0, now = 0, length = (int)strlen(text);

	CHECK(ioctl(r->fd, FIONREAD, &before) == 0);
	CHECK(write(master, text, strlen(text)) == (ssize_t)length);
	for (int turn = 0; turn < 5000 && now < before + length; turn++) {
		struct pollfd readable = {.fd = r->fd, .events = POLLIN};

		poll(&readable, 1, 1);
		CHECK(ioctl(r->fd, FIONREAD, &now) == 0);
		if (now < before + length)
			usleep(1000);
	}
	CHECK(now == before + length);
}

static void test_parse_baud(void)
{
	uint32_t baud = 0;

	CHECK(gps_gpd_parse_baud("4800", &baud) && baud == 4800);
	CHECK(gps_gpd_parse_baud("9600", &baud) && baud == 9600);
	CHECK(gps_gpd_parse_baud("115200", &baud) && baud == 115200);
	CHECK(gps_gpd_parse_baud("921600", &baud) && baud == 921600);
	baud = 1;
	CHECK(!gps_gpd_parse_baud("", &baud));
	CHECK(!gps_gpd_parse_baud("0", &baud));
	CHECK(!gps_gpd_parse_baud("9601", &baud));
	CHECK(!gps_gpd_parse_baud("9600 ", &baud));
	CHECK(!gps_gpd_parse_baud("-9600", &baud));
	CHECK(!gps_gpd_parse_baud("fast", &baud));
	CHECK(!gps_gpd_parse_baud("99999999999999999999999", &baud));
	CHECK(baud == 1);
}

static void test_nothing_plugged_in(void)
{
	struct gps_gpd_receiver r;

	/* Other files of the directory are no devices. */
	fixture_put("null", "");
	fixture_put("tty0", "");
	gps_gpd_receiver_init(&r, fixture_root, NULL, 0);
	CHECK(r.watch >= 0);
	gps_gpd_receiver_step(&r, 100);
	CHECK(r.fd < 0);
	CHECK(r.device.state == GPS_GPD_DEVICE_NONE);
	CHECK(r.device.path[0] == '\0' && r.device.error == 0);
	CHECK(r.nmea.fix.has == 0);
	/* The directory is read again later. */
	CHECK(gps_gpd_receiver_wait(&r, 100) == 2000);
	CHECK(gps_gpd_receiver_wait(&r, 101.5) == 500);
	CHECK(gps_gpd_receiver_wait(&r, 103) == 0);
	gps_gpd_receiver_close(&r);
	CHECK(r.watch < 0);
	unlink(fixture_path("null"));
	unlink(fixture_path("tty0"));
}

static void test_plugged_in_and_out(void)
{
	struct gps_gpd_receiver r;
	int master;

	gps_gpd_receiver_init(&r, fixture_root, NULL, 0);
	gps_gpd_receiver_step(&r, 100);
	CHECK(r.fd < 0);
	/* Plugged in: listened to at once, before the directory would be
	 * read again. */
	master = plug("ttyUSB0");
	gps_gpd_receiver_step(&r, 100.1);
	CHECK(r.fd >= 0);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	CHECK(strcmp(r.device.path, fixture_path("ttyUSB0")) == 0);
	CHECK(r.device.baud == 9600);
	CHECK(gps_gpd_receiver_wait(&r, 100.1) == 2000);
	/* Its first sentence makes it the receiver. */
	say(&r, master, GGA);
	gps_gpd_receiver_step(&r, 100.2);
	CHECK(r.device.state == GPS_GPD_DEVICE_READING);
	CHECK(r.nmea.fix.has & GPS_GPD_FIX_POSITION);
	CHECK(fabs(r.nmea.fix.latitude - 48.1173) < 1e-6);
	CHECK(!(r.nmea.fix.has & GPS_GPD_FIX_SPEED));
	say(&r, master, RMC);
	gps_gpd_receiver_step(&r, 100.3);
	CHECK(r.nmea.fix.has & GPS_GPD_FIX_SPEED);
	CHECK(gps_gpd_receiver_wait(&r, 100.3) == 5000);
	/* Unplugged: let go, and its fix with it. */
	unplug(master, "ttyUSB0");
	gps_gpd_receiver_step(&r, 100.4);
	CHECK(r.fd < 0);
	CHECK(r.device.state == GPS_GPD_DEVICE_NONE);
	CHECK(r.device.path[0] == '\0' && r.device.error == 0);
	CHECK(r.nmea.fix.has == 0);
	/* Plugged in again, under another name or the same one. */
	master = plug("ttyACM3");
	gps_gpd_receiver_step(&r, 100.5);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	CHECK(strcmp(r.device.path, fixture_path("ttyACM3")) == 0);
	say(&r, master, RMC);
	gps_gpd_receiver_step(&r, 100.6);
	CHECK(r.device.state == GPS_GPD_DEVICE_READING);
	unplug(master, "ttyACM3");
	gps_gpd_receiver_step(&r, 100.7);
	CHECK(r.fd < 0);
	master = plug("ttyACM3");
	gps_gpd_receiver_step(&r, 100.8);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	unplug(master, "ttyACM3");
	gps_gpd_receiver_close(&r);
}

static void test_plugged_in_before_the_start(void)
{
	struct gps_gpd_receiver r;
	int first = plug("ttyUSB1"), second = plug("ttyUSB0");

	gps_gpd_receiver_init(&r, fixture_root, NULL, 0);
	gps_gpd_receiver_step(&r, 5);
	/* In the order of the names. */
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	CHECK(strcmp(r.device.path, fixture_path("ttyUSB0")) == 0);
	gps_gpd_receiver_close(&r);
	CHECK(r.fd < 0);
	unplug(first, "ttyUSB1");
	unplug(second, "ttyUSB0");
}

static void test_noise_around_the_sentences(void)
{
	struct gps_gpd_receiver r;
	char longest[600];
	int master = plug("ttyUSB0");

	gps_gpd_receiver_init(&r, fixture_root, NULL, 0);
	gps_gpd_receiver_step(&r, 1);
	/* What a line at another rate looks like, a sentence cut short, one
	 * that is damaged, one that never ends: none is a sentence. */
	say(&r, master, "\xff\xfe\x80\x01 noise\r\n");
	say(&r, master, "$GPGGA,123519,4807.038,N,0113\r\n");
	say(&r, master,
	    "$GPGGA,123519,4807.038,S,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47"
	    "\r\n");
	memset(longest, '7', sizeof(longest) - 1);
	longest[0] = '$';
	longest[sizeof(longest) - 1] = '\0';
	say(&r, master, longest);
	gps_gpd_receiver_step(&r, 1.1);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	/* A sentence starts at its "$", whatever came before on the line. */
	say(&r, master, "\x80\x90" GGA);
	gps_gpd_receiver_step(&r, 1.2);
	CHECK(r.device.state == GPS_GPD_DEVICE_READING);
	CHECK(r.nmea.fix.has & GPS_GPD_FIX_POSITION);
	/* Two sentences in a write, one in two. */
	say(&r, master, RMC "$GPGSA,A,3,04,05,,09,12,,,24,,,,,2.5,");
	gps_gpd_receiver_step(&r, 1.3);
	CHECK(r.nmea.fix.has & GPS_GPD_FIX_SPEED);
	CHECK(!(r.nmea.fix.has & GPS_GPD_FIX_MODE));
	say(&r, master, "1.3,2.1*39\r\n");
	gps_gpd_receiver_step(&r, 1.4);
	CHECK(r.nmea.fix.mode == GPS_GPD_MODE_3D);
	gps_gpd_receiver_close(&r);
	unplug(master, "ttyUSB0");
}

static void test_a_device_that_is_no_receiver(void)
{
	static const uint32_t rates[] = {9600,	 4800,	38400,
					 115200, 57600, 19200};
	struct gps_gpd_receiver r;
	int other = plug("ttyUSB0"), master;
	double now = 10;

	gps_gpd_receiver_init(&r, fixture_root, NULL, 0);
	gps_gpd_receiver_step(&r, now);
	/* Each rate is listened to for a while, then the next one. */
	for (size_t i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
		CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
		CHECK(r.device.baud == rates[i]);
		say(&r, other, "AT+CGMI\r\nOK\r\n");
		gps_gpd_receiver_step(&r, now + 1.9);
		CHECK(r.device.baud == rates[i]);
		now += 2;
		gps_gpd_receiver_step(&r, now);
	}
	/* No sentence at any rate: set aside, without an error. */
	CHECK(r.fd < 0);
	CHECK(r.device.state == GPS_GPD_DEVICE_NONE);
	CHECK(r.device.path[0] == '\0' && r.device.error == 0);
	gps_gpd_receiver_step(&r, now + 29);
	CHECK(r.fd < 0);
	/* A receiver plugged in meanwhile is found. */
	master = plug("ttyUSB1");
	gps_gpd_receiver_step(&r, now + 29.5);
	CHECK(strcmp(r.device.path, fixture_path("ttyUSB1")) == 0);
	say(&r, master, GGA);
	gps_gpd_receiver_step(&r, now + 29.6);
	CHECK(r.device.state == GPS_GPD_DEVICE_READING);
	unplug(master, "ttyUSB1");
	gps_gpd_receiver_step(&r, now + 29.7);
	CHECK(r.fd < 0);
	/* The other device is given another chance later. */
	gps_gpd_receiver_step(&r, now + 31.7);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	CHECK(strcmp(r.device.path, fixture_path("ttyUSB0")) == 0);
	gps_gpd_receiver_close(&r);
	unplug(other, "ttyUSB0");
}

static void test_a_receiver_that_falls_silent(void)
{
	struct gps_gpd_receiver r;
	int master = plug("ttyUSB0");

	gps_gpd_receiver_init(&r, fixture_root, NULL, 0);
	gps_gpd_receiver_step(&r, 1);
	say(&r, master, GGA);
	gps_gpd_receiver_step(&r, 2);
	CHECK(r.device.state == GPS_GPD_DEVICE_READING);
	/* Noise does not count for a sentence. */
	say(&r, master, "noise\r\n");
	gps_gpd_receiver_step(&r, 6.9);
	CHECK(r.device.state == GPS_GPD_DEVICE_READING);
	gps_gpd_receiver_step(&r, 7);
	CHECK(r.fd < 0);
	CHECK(r.device.state == GPS_GPD_DEVICE_NONE);
	CHECK(r.nmea.fix.has == 0);
	/* It is listened to again once the directory is read again. */
	gps_gpd_receiver_step(&r, 8);
	CHECK(r.fd < 0);
	gps_gpd_receiver_step(&r, 9);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	gps_gpd_receiver_close(&r);
	unplug(master, "ttyUSB0");
}

static void test_a_device_that_cannot_be_opened(void)
{
	struct gps_gpd_receiver r;
	int master;

	/* No terminal behind this name. */
	fixture_put("ttyUSB0", "");
	gps_gpd_receiver_init(&r, fixture_root, NULL, 0);
	gps_gpd_receiver_step(&r, 1);
	CHECK(r.fd < 0);
	CHECK(r.device.state == GPS_GPD_DEVICE_NONE);
	CHECK(r.device.error == ENOTTY);
	CHECK(strcmp(r.device.path, fixture_path("ttyUSB0")) == 0);
	/* The clients are told so for as long as it lasts. */
	gps_gpd_receiver_step(&r, 3);
	gps_gpd_receiver_step(&r, 5);
	CHECK(r.device.error == ENOTTY);
	/* Another device is opened all the same. */
	master = plug("ttyUSB1");
	gps_gpd_receiver_step(&r, 5.1);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	CHECK(r.device.error == 0);
	CHECK(strcmp(r.device.path, fixture_path("ttyUSB1")) == 0);
	unplug(master, "ttyUSB1");
	gps_gpd_receiver_step(&r, 5.2);
	CHECK(r.device.error == ENOTTY);
	/* Gone, there is nothing to tell. */
	unlink(fixture_path("ttyUSB0"));
	gps_gpd_receiver_step(&r, 5.3);
	CHECK(r.device.error == 0 && r.device.path[0] == '\0');
	gps_gpd_receiver_close(&r);
}

static void test_a_named_device_and_rate(void)
{
	struct gps_gpd_receiver r;
	char path[4096];
	int other = plug("ttyUSB0"), master;

	/* Under a name that is not looked for, and not there yet. */
	snprintf(path, sizeof(path), "%s", fixture_path("gps0"));
	gps_gpd_receiver_init(&r, "/nonexistent", path, 4800);
	gps_gpd_receiver_step(&r, 1);
	CHECK(r.device.state == GPS_GPD_DEVICE_NONE);
	CHECK(r.device.error == ENOENT);
	CHECK(strcmp(r.device.path, path) == 0);
	master = plug("gps0");
	gps_gpd_receiver_step(&r, 1.1);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	CHECK(r.device.baud == 4800 && r.device.error == 0);
	CHECK(strcmp(r.device.path, path) == 0);
	/* No other rate is listened at. */
	gps_gpd_receiver_step(&r, 3.1);
	CHECK(r.fd < 0);
	gps_gpd_receiver_step(&r, 33.1);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	CHECK(r.device.baud == 4800);
	say(&r, master, GGA);
	gps_gpd_receiver_step(&r, 33.2);
	CHECK(r.device.state == GPS_GPD_DEVICE_READING);
	/* Unplugged, it is the only device looked for. */
	unplug(master, "gps0");
	gps_gpd_receiver_step(&r, 33.3);
	gps_gpd_receiver_step(&r, 35.3);
	CHECK(r.device.state == GPS_GPD_DEVICE_NONE);
	CHECK(r.device.error == ENOENT);
	gps_gpd_receiver_close(&r);

	/* A rate alone: the devices are looked for, at that rate only. */
	gps_gpd_receiver_init(&r, fixture_root, NULL, 115200);
	gps_gpd_receiver_step(&r, 1);
	CHECK(r.device.state == GPS_GPD_DEVICE_PROBING);
	CHECK(r.device.baud == 115200);
	gps_gpd_receiver_step(&r, 3);
	CHECK(r.fd < 0);
	gps_gpd_receiver_close(&r);

	/* A name without a directory is one of the current directory. */
	gps_gpd_receiver_init(&r, fixture_root, "nonexistent-gps", 0);
	gps_gpd_receiver_step(&r, 1);
	CHECK(r.device.error == ENOENT);
	gps_gpd_receiver_close(&r);
	unplug(other, "ttyUSB0");
}

static void test_a_directory_that_is_not_there(void)
{
	struct gps_gpd_receiver r;

	gps_gpd_receiver_init(&r, "/nonexistent", NULL, 0);
	CHECK(r.watch < 0);
	gps_gpd_receiver_step(&r, 1);
	CHECK(r.device.state == GPS_GPD_DEVICE_NONE && r.device.error == 0);
	CHECK(gps_gpd_receiver_wait(&r, 1) == 2000);
	gps_gpd_receiver_close(&r);
}

int main(void)
{
	fixture_init();
	test_parse_baud();
	test_nothing_plugged_in();
	test_plugged_in_and_out();
	test_plugged_in_before_the_start();
	test_noise_around_the_sentences();
	test_a_device_that_is_no_receiver();
	test_a_receiver_that_falls_silent();
	test_a_device_that_cannot_be_opened();
	test_a_named_device_and_rate();
	test_a_directory_that_is_not_there();
	fixture_free();
	if (failures)
		return 1;
	puts("receiver tests passed");
	return 0;
}
