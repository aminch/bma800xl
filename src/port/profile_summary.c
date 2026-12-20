/*
 * profile_summary.c - what a profile sets up, from its saved files.
 *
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
 * Reads the files only (through the profiles core), never the running
 * emulator, so any profile can be summed up. A setting comes from the
 * profile's bma800xl.cfg, then cmdline.txt, as at start-up (platform.c's
 * arguments win over atari800.cfg); the rest from its atari800.cfg, whose
 * keys and values are atari800's own (cfg.c, sysrom.c, cartridge.c,
 * pbi_mio.c, pbi_bb.c).
 */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../host.h"
#include "../options_keys.h"
#include "../profiles/profiles.h"
#include "profile_summary.h"

/* A BMA800XL setting: the profile's own, else cmdline.txt's. Returns 0 if
   neither has it. */
static int setting(const char *id, const char *key, char *out, int size)
{
	const char *value;
	if (profiles_read_value(id, OPTIONS_SETTINGS_FILE, key, out, size) == PROFILES_OK)
		return 1;
	value = host_option_cmdline(key);
	snprintf(out, (size_t) size, "%s", value != NULL ? value : "");
	return value != NULL;
}

static int setting_on(const char *id, const char *key)
{
	char value[16];
	setting(id, key, value, sizeof(value));
	return strcmp(value, "1") == 0 || strcmp(value, "on") == 0
	    || strcmp(value, "yes") == 0 || strcmp(value, "true") == 0;
}

/* A value in the profile's atari800.cfg, or "". */
static void atari(const char *id, const char *key, char *out, int size)
{
	profiles_read_value(id, DEFAULT_CFG_NAME, key, out, size);
}

/* The file name of PATH, or "" when PATH names no file. */
static void file_name(const char *path, char *out, int size)
{
	const char *slash = strrchr(path, '/');
	if (path[0] == '\0' || strcmp(path, "Empty") == 0 || strcmp(path, "None") == 0)
		path = "";
	else if (slash != NULL)
		path = slash + 1;
	snprintf(out, (size_t) size, "%s", path);
}

/* The machine, as platform.c's -atari, -xl, -xe, ... or atari800.cfg's
   MACHINE_TYPE and RAM_SIZE. */
static void machine(const char *id, ProfileSummary *s)
{
	static const struct {
		const char *value, *name;
		int ram_kb;
	} machines[] = {
		{"400", "400/800", 0}, {"800", "400/800", 0}, {"1200xl", "1200XL", 64},
		{"xe", "130XE", 128}, {"130xe", "130XE", 128}, {"320xe", "320XE", 320},
		{"xegs", "XEGS", 64}, {"5200", "5200", 16}
	};
	char value[32];
	unsigned i;
	if (setting(id, "machine", value, sizeof(value))) {
		snprintf(s->machine, sizeof(s->machine), "800XL");
		s->ram_kb = 64;
		for (i = 0; i < sizeof(machines) / sizeof(machines[0]); i++) {
			if (strcmp(value, machines[i].value) == 0) {
				snprintf(s->machine, sizeof(s->machine), "%s", machines[i].name);
				s->ram_kb = machines[i].ram_kb;
			}
		}
		if (s->ram_kb == 0) {
			atari(id, "RAM_SIZE", value, sizeof(value));
			s->ram_kb = atoi(value);
		}
		return;
	}
	atari(id, "MACHINE_TYPE", value, sizeof(value));
	if (strcmp(value, "Atari 5200") == 0) {
		snprintf(s->machine, sizeof(s->machine), "5200");
		s->ram_kb = 16;
		return;
	}
	if (strcmp(value, "Atari 400/800") == 0)
		snprintf(s->machine, sizeof(s->machine), "400/800");
	atari(id, "RAM_SIZE", value, sizeof(value));
	/* atari800's default: an XL/XE with 64K. */
	s->ram_kb = value[0] != '\0' ? atoi(value) : 64;
	if (s->machine[0] != '\0')
		return;
	atari(id, "BUILTIN_GAME", value, sizeof(value));
	if (strcmp(value, "1") == 0) {
		snprintf(s->machine, sizeof(s->machine), "XEGS");
		return;
	}
	atari(id, "KEYBOARD_LEDS", value, sizeof(value));
	if (strcmp(value, "1") == 0)
		snprintf(s->machine, sizeof(s->machine), "1200XL");
	else
		snprintf(s->machine, sizeof(s->machine), "%s", s->ram_kb == 64 ? "800XL"
		         : s->ram_kb == 128 ? "130XE" : s->ram_kb == 320 ? "320XE" : "XL/XE");
}

/* An OS_*_VERSION or BASIC_VERSION value (sysrom.c) for the menu. */
static void rom_version(const char *value, const char *altirra, char *out, int size)
{
	if (value[0] == '\0' || strcmp(value, "AUTO") == 0)
		snprintf(out, (size_t) size, "Automatic");
	else if (strcmp(value, "ALTIRRA") == 0)
		snprintf(out, (size_t) size, "%s", altirra);
	else if (strcmp(value, "CUSTOM") == 0)
		snprintf(out, (size_t) size, "Custom");
	else
		snprintf(out, (size_t) size, "rev. %s", value);
}

static void roms(const char *id, ProfileSummary *s)
{
	char value[32];
	int xl = strcmp(s->machine, "400/800") != 0 && strcmp(s->machine, "5200") != 0;
	atari(id, strcmp(s->machine, "5200") == 0 ? "OS_5200_VERSION"
	          : xl ? "OS_XL/XE_VERSION" : "OS_400/800_VERSION", value, sizeof(value));
	rom_version(value, "Altirra OS", s->os, sizeof(s->os));
	/* Only the 5200 has no BASIC; a 400/800 (and an XL/XE with external
	   BASIC) gets it as a cartridge (cartridge.c). */
	if (strcmp(s->machine, "5200") == 0)
		return;
	/* As platform.c's -basic and -nobasic. */
	if (setting(id, "basic", value, sizeof(value))) {
		if (strcmp(value, "1") != 0 && strcmp(value, "on") != 0) {
			snprintf(s->basic, sizeof(s->basic), "Off");
			return;
		}
	}
	else {
		/* atari800 starts without BASIC unless DISABLE_BASIC=0. */
		atari(id, "DISABLE_BASIC", value, sizeof(value));
		if (strcmp(value, "0") != 0) {
			snprintf(s->basic, sizeof(s->basic), "Off");
			return;
		}
	}
	atari(id, "BASIC_VERSION", value, sizeof(value));
	if (value[0] == '\0' || strcmp(value, "AUTO") == 0)
		snprintf(s->basic, sizeof(s->basic), "On");
	else
		rom_version(value, "Altirra BASIC", s->basic, sizeof(s->basic));
}

/* The images in the disk set file PATH, read as platform.c's
   load_disk_set does: one line for each of D1: to D8:. */
static void disk_set(const char *path, ProfileSummary *s)
{
	char line[FILENAME_MAX];
	FILE *fp;
	int i;

	if (path[0] == '\0' || (fp = fopen(path, "r")) == NULL)
		return;
	for (i = 0; i < 8 && fgets(line, sizeof(line), fp) != NULL; i++) {
		line[strcspn(line, "\r\n")] = '\0';
		if (strcmp(line, "Off") != 0)
			file_name(line, s->disks[i], sizeof(s->disks[i]));
	}
	fclose(fp);
}

static void ports(const char *id, ProfileSummary *s)
{
	char key[16], value[16], *p = s->ports, *end = s->ports + sizeof(s->ports);
	int port;
	for (port = 1; port <= 4; port++) {
		snprintf(key, sizeof(key), "joy%d_mode", port);
		setting(id, key, value, sizeof(value));
		if (strcmp(value, "paddles") == 0)
			p += snprintf(p, (size_t) (end - p), "%s%d Paddles", p == s->ports ? "" : ", ", port);
	}
	if (setting_on(id, "gpio_joysticks") && p < end)
		snprintf(p, (size_t) (end - p), "%sGPIO joysticks", p == s->ports ? "" : ", ");
}

void BMA_ProfileSummary(const char *id, ProfileSummary *s)
{
	char value[FILENAME_MAX];
	memset(s, 0, sizeof(*s));

	machine(id, s);
	if (!setting(id, "tv", value, sizeof(value)))
		atari(id, "DEFAULT_TV_MODE", value, sizeof(value));
	snprintf(s->tv, sizeof(s->tv), "%s",
	         strcmp(value, "ntsc") == 0 || strcmp(value, "NTSC") == 0 ? "NTSC" : "PAL");
	setting(id, "resolution", s->resolution, sizeof(s->resolution));
	roms(id, s);

	/* A removed cartridge keeps its file name with CARTRIDGE_TYPE=0; only a
	   file name with no type is inserted as of unknown type (cartridge.c's
	   CARTRIDGE_ReadConfig and InitInsert). */
	atari(id, "CARTRIDGE_TYPE", value, sizeof(value));
	if (strcmp(value, "0") != 0) {
		atari(id, "CARTRIDGE_FILENAME", value, sizeof(value));
		file_name(value, s->cartridge, sizeof(s->cartridge));
	}

	setting(id, "pbi", value, sizeof(value));
	if (strcmp(value, "mio") == 0 || strcmp(value, "bb") == 0) {
		int mio = value[0] == 'm';
		snprintf(s->hard_disk, sizeof(s->hard_disk), "%s", mio ? "ICD MIO" : "CSS Black Box");
		atari(id, mio ? "MIO_SCSI_DISK" : "BB_SCSI_DISK", value, sizeof(value));
		file_name(value, s->hard_disk_image, sizeof(s->hard_disk_image));
	}

	setting(id, "disk_set", value, sizeof(value));
	file_name(value, s->disk_set, sizeof(s->disk_set));
	disk_set(value, s);
	setting(id, "autostart", value, sizeof(value));
	file_name(value, s->autostart, sizeof(s->autostart));

	ports(id, s);
	setting(id, "keyboard", value, sizeof(value));
	snprintf(s->keyboard, sizeof(s->keyboard), "%s", strcmp(value, "uk") == 0 ? "UK"
	         : strcmp(value, "de") == 0 ? "German"
	         : strcmp(value, "no") == 0 ? "Norwegian" : "US");

	if (setting_on(id, "crt_shader"))
		snprintf(s->picture, sizeof(s->picture), "%s",
		         setting_on(id, "crt_curvature") ? "CRT, curved" : "CRT");
	else
		snprintf(s->picture, sizeof(s->picture), "%s", setting_on(id, "smooth") ? "Smooth" : "Sharp");
}
