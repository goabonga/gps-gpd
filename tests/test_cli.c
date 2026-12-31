/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris <goabonga@pm.me> */

#include "gps-gpd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

#define CHECK(cond)                                                            \
	do {                                                                   \
		if (!(cond)) {                                                 \
			fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, \
				__LINE__, #cond);                              \
			failures++;                                            \
		}                                                              \
	} while (0)

typedef struct run {
	int status;
	char out[4096], err[4096];
	gps_gpd_options options;
} run;

static void slurp(FILE *f, char *buf, size_t cap)
{
	size_t n = 0;

	if (fseek(f, 0, SEEK_SET) == 0)
		n = fread(buf, 1, cap - 1, f);
	buf[n] = '\0';
	fclose(f);
}

static run cli(int argc, const char *const *args)
{
	run r;
	char *argv[8];
	FILE *out = tmpfile(), *err = tmpfile();

	if (!out || !err) {
		perror("tmpfile");
		exit(1);
	}
	for (int i = 0; i < argc; i++)
		argv[i] = (char *)args[i];
	argv[argc] = NULL;
	r.status = gps_gpd_cli(argc, argv, out, err, &r.options);
	slurp(out, r.out, sizeof(r.out));
	slurp(err, r.err, sizeof(r.err));
	return r;
}

static void test_version(void)
{
	const char *args[] = {"gps", "--version"};
	run r = cli(2, args);

	CHECK(r.status == 0);
	CHECK(strcmp(r.out, GPS_GPD_VERSION "\n") == 0);
	CHECK(r.err[0] == '\0');
}

static void test_interface(void)
{
	const char *args[] = {"gps"};
	run r = cli(1, args);

	CHECK(r.status == -1);
	CHECK(r.out[0] == '\0');
	CHECK(r.err[0] == '\0');
}

static void test_display_options(void)
{
	const char *args[] = {"gps", "--ascii", "--no-color"};
	const char *version[] = {"gps", "--no-color", "--version"};
	const char *late[] = {"gps", "--version", "--ascii"};
	run r;

	unsetenv("CTUI_ASCII");
	unsetenv("NO_COLOR");
	r = cli(3, args);
	CHECK(r.status == -1);
	CHECK(r.out[0] == '\0' && r.err[0] == '\0');
	CHECK(getenv("CTUI_ASCII") != NULL);
	CHECK(getenv("NO_COLOR") != NULL);
	r = cli(3, version);
	CHECK(r.status == 0);
	CHECK(strcmp(r.out, GPS_GPD_VERSION "\n") == 0);
	r = cli(3, late);
	CHECK(r.status == 2);
	unsetenv("CTUI_ASCII");
	unsetenv("NO_COLOR");
}

static void test_help(void)
{
	const char *args[] = {"gps", "--help"};
	run r = cli(2, args);

	CHECK(r.status == 0);
	CHECK(strncmp(r.out, "Usage: gps", 10) == 0);
	CHECK(strstr(r.out, "--ascii") && strstr(r.out, "--no-color"));
	CHECK(strstr(r.out, "--socket") && strstr(r.out, "--interval"));
	CHECK(r.err[0] == '\0');
}

static void test_dump_config(void)
{
	const char *args[] = {"gps", "--dump-config"};
	run r = cli(2, args);

	CHECK(r.status == 0);
	CHECK(strncmp(r.out, "# gps-gpd configuration", 23) == 0);
	CHECK(strstr(r.out, "[keybindings]\nhelp = [\"F1\", \"?\"]\n") != NULL);
	CHECK(strstr(r.out, "[theme]\n") != NULL);
	CHECK(r.err[0] == '\0');
}

static void test_check_config(void)
{
	char home[] = "/tmp/gps-gpd-cli-XXXXXX", folder[256], path[320];
	const char *args[] = {"gps", "--check-config"};

	if (!mkdtemp(home)) {
		CHECK(!"mkdtemp");
		return;
	}
	snprintf(folder, sizeof(folder), "%s/gps-gpd", home);
	snprintf(path, sizeof(path), "%s/config.toml", folder);
	setenv("XDG_CONFIG_HOME", home, 1);
	run r = cli(2, args);
	CHECK(r.status == 0);
	CHECK(strcmp(r.out, "Configuration valid: defaults\n") == 0);

	mkdir(folder, 0700);
	FILE *f = fopen(path, "w");
	if (f) {
		fputs("[keybindings]\nquit = \"x\"\n", f);
		fclose(f);
	}
	r = cli(2, args);
	CHECK(r.status == 0);
	CHECK(strstr(r.out, path) != NULL);

	f = fopen(path, "w");
	if (f) {
		fputs("[colours]\n", f);
		fclose(f);
	}
	r = cli(2, args);
	CHECK(r.status == 1);
	CHECK(strncmp(r.err, "gps: ", 5) == 0);
	CHECK(strstr(r.err, "unknown configuration table") != NULL);
	unlink(path);
	rmdir(folder);
	rmdir(home);
	unsetenv("XDG_CONFIG_HOME");
}

static void test_daemon_options(void)
{
	const char *none[] = {"gps"};
	const char *both[] = {"gps",	    "--socket", "/tmp/other.sock",
			      "--interval", "0.5",	"--ascii"};
	const char *command[] = {"gps", "--socket", "/tmp/other.sock",
				 "--version"};
	const char *bad[] = {"gps", "--interval", "never"};
	const char *zero[] = {"gps", "--interval", "0"};
	const char *missing[] = {"gps", "--socket"};
	run r;

	unsetenv("GPS_GPD_SOCKET");
	r = cli(1, none);
	CHECK(r.status == -1);
	CHECK(strcmp(r.options.socket, "/run/gps-gpd/gps-daemon.sock") == 0);
	CHECK(r.options.interval == 1);
	setenv("GPS_GPD_SOCKET", "/tmp/env.sock", 1);
	r = cli(1, none);
	CHECK(strcmp(r.options.socket, "/tmp/env.sock") == 0);
	/* The option wins over the environment. */
	r = cli(6, both);
	CHECK(r.status == -1);
	CHECK(strcmp(r.options.socket, "/tmp/other.sock") == 0);
	CHECK(r.options.interval == 0.5);
	unsetenv("GPS_GPD_SOCKET");
	unsetenv("CTUI_ASCII");
	/* They go before a command as the other options do. */
	r = cli(4, command);
	CHECK(r.status == 0);
	CHECK(strcmp(r.out, GPS_GPD_VERSION "\n") == 0);
	r = cli(3, bad);
	CHECK(r.status == 2);
	CHECK(strncmp(r.err, "Usage: gps", 10) == 0);
	r = cli(3, zero);
	CHECK(r.status == 2);
	r = cli(2, missing);
	CHECK(r.status == 2);
}

static void test_invalid_arguments(void)
{
	const char *unknown[] = {"gps", "--unknown"};
	const char *extra[] = {"gps", "--version", "extra"};
	run r = cli(2, unknown);

	CHECK(r.status == 2);
	CHECK(strncmp(r.err, "Usage: gps", 10) == 0);
	CHECK(r.out[0] == '\0');
	r = cli(3, extra);
	CHECK(r.status == 2);
	CHECK(strncmp(r.err, "Usage: gps", 10) == 0);
}

int main(void)
{
	test_version();
	test_interface();
	test_display_options();
	test_help();
	test_dump_config();
	test_check_config();
	test_daemon_options();
	test_invalid_arguments();
	if (failures) {
		fprintf(stderr, "%d check(s) failed\n", failures);
		return 1;
	}
	puts("all tests passed");
	return 0;
}
