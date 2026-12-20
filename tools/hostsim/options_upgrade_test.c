/*
 * options_upgrade_test.c
 *
 * BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
 * Copyright (C) 2026 aminch <https://github.com/aminch>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Tests src/options_upgrade.c on a folder standing in for the SD card
 * (tools/sdcard/sd_fs_posix.c), including power cuts part way
 * (SD_TEST_CRASH_AFTER, in a child process).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../src/options_keys.h"
#include "../../src/options_upgrade.h"

#define CARD "build/options_upgrade_card"
#define GLOBAL OPTIONS_GLOBAL_FILE
#define SETTINGS OPTIONS_SETTINGS_FILE

/* bma800xl.cfg as releases before config_version wrote it. */
static const char old_settings[] =
	"# BMA800XL settings, written by its menu (F1).\r\n"
	"# These win over the same options in cmdline.txt.\r\n"
	"network=wifi\r\n"
	"keyboard=uk\r\n"
	"webui_pin=1234\r\n"
	"joy1_mode=paddles\r\n"
	" enable_logging = file \r\n"
	"tv=ntsc\r\n";

static const char new_global[] =
	OPTIONS_GLOBAL_HEADER
	"config_version=1\r\n"
	"network=wifi\r\n"
	"webui_pin=1234\r\n"
	"enable_logging=file\r\n";

static const char new_settings[] =
	OPTIONS_SETTINGS_HEADER
	"config_version=1\r\n"
	"keyboard=uk\r\n"
	"joy1_mode=paddles\r\n"
	"tv=ntsc\r\n";

static int failed;

static void fail(const char *test, const char *what)
{
	fprintf(stderr, "FAIL  options upgrade: %s: %s\n", test, what);
	failed++;
}

static void path_of(const char *name, char *out, size_t size)
{
	snprintf(out, size, CARD "/%s", name);
}

static void reset_card(void)
{
	if (system("rm -rf " CARD " && mkdir -p " CARD) != 0) {
		fprintf(stderr, "cannot make " CARD "\n");
		exit(1);
	}
}

static void put(const char *name, const char *text)
{
	char path[256];
	FILE *f;
	path_of(name, path, sizeof(path));
	f = fopen(path, "wb");
	if (f == NULL || fputs(text, f) == EOF || fclose(f) != 0) {
		fprintf(stderr, "cannot write %s\n", path);
		exit(1);
	}
}

/* The file's text, or NULL if there is no such file. */
static const char *get(const char *name)
{
	static char buf[4][8192];
	static int slot;
	char path[256];
	FILE *f;
	size_t n;
	path_of(name, path, sizeof(path));
	f = fopen(path, "rb");
	if (f == NULL)
		return NULL;
	slot = (slot + 1) % 4;
	n = fread(buf[slot], 1, sizeof(buf[slot]) - 1, f);
	fclose(f);
	buf[slot][n] = '\0';
	return buf[slot];
}

static void expect_file(const char *test, const char *name, const char *text)
{
	const char *got = get(name);
	char what[128];
	if (text == NULL && got != NULL) {
		snprintf(what, sizeof(what), "%s should not be there", name);
		fail(test, what);
	} else if (text != NULL && (got == NULL || strcmp(got, text) != 0)) {
		snprintf(what, sizeof(what), "%s is not as expected (see " CARD ")", name);
		fail(test, what);
	}
}

static int upgrade(char *log, int log_size)
{
	return options_upgrade(log, log_size);
}

/* Runs the upgrade in a child process that loses power at rename number
   AFTER + 1. Returns 1 if it did. */
static int upgrade_with_power_cut(int after)
{
	char log[160];
	int status;
	pid_t pid = fork();
	if (pid == 0) {
		char n[16];
		snprintf(n, sizeof(n), "%d", after);
		setenv("SD_TEST_CRASH_AFTER", n, 1);
		upgrade(log, sizeof(log));
		_exit(0);
	}
	return pid > 0 && waitpid(pid, &status, 0) == pid
	       && WIFEXITED(status) && WEXITSTATUS(status) == 3;
}

int main(void)
{
	char log[160];
	int rc, after;

	setenv("SD_TEST_ROOT", CARD, 1);

	/* A fresh card: nothing to do, nothing written. */
	reset_card();
	rc = upgrade(log, sizeof(log));
	if (rc != 0 || log[0] != '\0')
		fail("fresh card", "something was done");
	expect_file("fresh card", GLOBAL, NULL);
	expect_file("fresh card", SETTINGS, NULL);

	/* An old bma800xl.cfg: the global settings move. */
	reset_card();
	put(SETTINGS, old_settings);
	rc = upgrade(log, sizeof(log));
	if (rc != 1)
		fail("old settings", "not upgraded");
	if (strcmp(log, "Settings: moved network, webui_pin, enable_logging to "
	                GLOBAL) != 0)
		fail("old settings", "log line not as expected");
	expect_file("old settings", GLOBAL, new_global);
	expect_file("old settings", SETTINGS, new_settings);

	/* Run again: nothing more to do. */
	rc = upgrade(log, sizeof(log));
	if (rc != 0 || log[0] != '\0')
		fail("upgraded card", "upgraded again");
	expect_file("upgraded card", GLOBAL, new_global);
	expect_file("upgraded card", SETTINGS, new_settings);

	/* No global settings in it: both files still get config_version. */
	reset_card();
	put(SETTINGS, "tv=pal\n");
	rc = upgrade(log, sizeof(log));
	if (rc != 1 || strcmp(log, "Settings: " SETTINGS " upgraded") != 0)
		fail("no global settings", "not upgraded");
	expect_file("no global settings", GLOBAL,
	            OPTIONS_GLOBAL_HEADER "config_version=1\r\n");
	expect_file("no global settings", SETTINGS,
	            OPTIONS_SETTINGS_HEADER "config_version=1\r\ntv=pal\r\n");

	/* bma800xl-global.cfg already there: its values are kept, and the ones
	   it lacks are added. */
	reset_card();
	put(GLOBAL, "config_version=1\nnetwork=ethernet\n");
	put(SETTINGS, old_settings);
	rc = upgrade(log, sizeof(log));
	if (rc != 1 || strcmp(log, "Settings: moved webui_pin, enable_logging to "
	                           GLOBAL) != 0)
		fail("global file there", "not upgraded as expected");
	expect_file("global file there", GLOBAL,
	            OPTIONS_GLOBAL_HEADER "config_version=1\r\n"
	            "network=ethernet\r\nwebui_pin=1234\r\nenable_logging=file\r\n");
	expect_file("global file there", SETTINGS, new_settings);

	/* A settings file from this release is left alone. */
	reset_card();
	put(SETTINGS, "config_version=1\nnetwork=wifi\n");
	rc = upgrade(log, sizeof(log));
	if (rc != 0)
		fail("current settings", "changed");
	expect_file("current settings", SETTINGS, "config_version=1\nnetwork=wifi\n");
	expect_file("current settings", GLOBAL, NULL);

	/* A power cut at each rename: the next boot finishes the upgrade. */
	for (after = 0; after < 2; after++) {
		char test[32];
		snprintf(test, sizeof(test), "power cut at rename %d", after + 1);
		reset_card();
		put(SETTINGS, old_settings);
		if (!upgrade_with_power_cut(after)) {
			fail(test, "the power cut didn't happen");
			continue;
		}
		rc = upgrade(log, sizeof(log));
		if (rc < 0)
			fail(test, log);
		expect_file(test, GLOBAL, new_global);
		expect_file(test, SETTINGS, new_settings);
		expect_file(test, GLOBAL ".new", NULL);
		expect_file(test, SETTINGS ".new", NULL);
	}

	/* A half-written bma800xl.cfg.new next to the old file is removed. */
	reset_card();
	put(SETTINGS, old_settings);
	put(SETTINGS ".new", "keyb");
	rc = upgrade(log, sizeof(log));
	if (rc != 1)
		fail("half-written file", "not upgraded");
	expect_file("half-written file", GLOBAL, new_global);
	expect_file("half-written file", SETTINGS, new_settings);
	expect_file("half-written file", SETTINGS ".new", NULL);

	if (failed)
		return 1;
	puts("PASS settings upgrade to bma800xl-global.cfg");
	return 0;
}
