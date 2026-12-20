/*
 * menu.c - the BMA800XL menu.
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
 * BMA800XL's own settings (network, controllers, video, sound, hard disk,
 * power) and information, shown with atari800's menu code so it looks and
 * works like atari800's menu, which is one item away. F1, the gamepad's
 * Home button or Select+Start open it. Settings are saved in the running
 * profile's bma800xl.cfg, and the Pi's own (network, logging, ...) in
 * bma800xl-global.cfg. Controller screens are in menu_controllers.c, the
 * Profiles screens in menu_profiles.c.
 *
 * Video, Mode (PAL or NTSC, and the display's mode) also writes video.txt,
 * which config.txt includes. hdmi_group, hdmi_mode (CTA modes 4, 16, 19 and
 * 31), sdtv_mode, include and the [pi4] filter are from the Raspberry Pi
 * documentation of config.txt.
 */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "akey.h"
#include "atari.h"
#include "cfg.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "pbi_bb.h"
#include "pbi_mio.h"
#include "platform.h"
#include "sound.h"
#include "ui.h"
#include "ui_basic.h"
#include "util.h"

#include "../host.h"
#include "../profiles/profiles.h"
#include "bma800xl.h"
#include "menu.h"

#ifndef BMA800XL_VERSION
#define BMA800XL_VERSION "dev"
#endif

/* The version with the git commit, when the build gives one. */
#ifdef BMA800XL_GIT
#define BMA800XL_FULL_VERSION BMA800XL_VERSION " (" BMA800XL_GIT ")"
#else
#define BMA800XL_FULL_VERSION BMA800XL_VERSION
#endif

#define WPA_CONFIG "wpa_supplicant.conf"

/* Something changed that only takes effect after a reboot. */
static int reboot_needed = FALSE;

/* Reboots or shuts down now, closing atari800's files first. */
static void power(int off)
{
	bma_request_power(off);
	BMA_MenuRequests();
}

/* ---- Settings ------------------------------------------------------------ */

void BMA_MenuSaveSetting(const char *name, const char *value)
{
	if (!host_option_set(name, value) || !host_options_save())
		UI_driver->fMessage("Cannot save the settings", 1);
}

void BMA_MenuSaveSettingInt(const char *name, int value)
{
	char text[16];
	snprintf(text, sizeof(text), "%d", value);
	BMA_MenuSaveSetting(name, text);
}

int BMA_MenuSettingOn(const char *name, int default_value)
{
	const char *value = host_option(name, NULL);
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "yes") == 0
	    || strcmp(value, "true") == 0 || strcmp(value, "on") == 0;
}

UWORD BMA_MenuCheckFlags(int on)
{
	return UI_ITEM_CHECK | (on ? UI_ITEM_CHECKED : 0);
}

/* Shows CHOICES (NULL-terminated) as a popup; returns the index chosen, or
   -1 if cancelled. */
int BMA_MenuChoose(const char *title, const char *const choices[], int current)
{
	static UI_tMenuItem items[24];
	int n;
	for (n = 0; choices[n] != NULL && n < 23; n++) {
		items[n].flags = UI_ITEM_ACTION;
		items[n].retval = n;
		items[n].prefix = NULL;
		items[n].item = (char *) choices[n];
		items[n].suffix = NULL;
	}
	items[n].flags = UI_ITEM_END;
	return UI_driver->fSelect(title, UI_SELECT_POPUP, current, items, NULL);
}

/* Index of VALUE in VALUES (NULL-terminated), or 0. */
int BMA_MenuValueIndex(const char *const values[], const char *value)
{
	int i;
	for (i = 0; value != NULL && values[i] != NULL; i++)
		if (strcmp(values[i], value) == 0)
			return i;
	return 0;
}

/* ---- Information ------------------------------------------------------------ */

static const char *machine_name(void)
{
	switch (Atari800_machine_type) {
	case Atari800_MACHINE_800:
		return "Atari 400/800";
	case Atari800_MACHINE_5200:
		return "Atari 5200";
	default:
		if (Atari800_builtin_game)
			return "Atari XEGS";
		if (MEMORY_ram_size == 128)
			return "Atari 130XE";
		if (MEMORY_ram_size > 128)
			return "Atari 320XE";
		if (Atari800_keyboard_leds)
			return "Atari 1200XL";
		return "Atari 800XL";
	}
}

static void machine_line(char *text, unsigned size)
{
	int w, h;
	host_display_size(&w, &h);
	snprintf(text, size, "%s %s, %dx%d %.0fHz", machine_name(),
	         Atari800_tv_mode == Atari800_TV_PAL ? "PAL" : "NTSC",
	         w, h, BMA_RefreshRate());
}

static void network_line(char *text, unsigned size)
{
	char status[40];
	host_network_status(status, sizeof(status));
	snprintf(text, size, "Network: %s", status);
}

/* fInfoScreen wants lines ended by '\0' and the text ended by '\n'. */
static void info_screen(const char *title, const char *const lines[])
{
	static char text[2048];
	char *p = text;
	int i;
	for (i = 0; lines[i] != NULL; i++) {
		size_t len = strlen(lines[i]);
		if (p + len + 2 >= text + sizeof(text))
			break;
		memcpy(p, lines[i], len + 1);
		p += len + 1;
	}
	*p = '\n';
	UI_driver->fInfoScreen(title, text);
}

static void about(void)
{
	char version[40], model[40], machine[64], network[64];
	const char *lines[24];
	int n = 0;
	snprintf(version, sizeof(version), "Version %s", BMA800XL_FULL_VERSION);
	snprintf(model, sizeof(model), "%.38s", host_model_name());
	machine_line(machine, sizeof(machine));
	network_line(network, sizeof(network));
	lines[n++] = "BMA800XL";
	lines[n++] = "Bare metal Atari 800XL emulator";
	lines[n++] = version;
	lines[n++] = "";
	lines[n++] = "atari800 " PACKAGE_VERSION;
	lines[n++] = "  atari800.github.io";
	lines[n++] = "Circle by Rene Stange";
	lines[n++] = "Display, sound, network";
	lines[n++] = " and WebUI from BMC64";
	lines[n++] = "";
	lines[n++] = model;
	lines[n++] = machine;
	lines[n++] = network;
	lines[n++] = "";
	lines[n++] = "github.com/aminch/bma800xl";
	lines[n] = NULL;
	info_screen("About BMA800XL", lines);
}

static void licence(void)
{
	static const char *const lines[] = {
		"BMA800XL is free software: you can",
		"redistribute it and/or modify it under",
		"the terms of the GNU General Public",
		"License, version 3 or (at your option)",
		"any later version.",
		"",
		"It is distributed in the hope that it",
		"will be useful, but WITHOUT ANY",
		"WARRANTY; without even the implied",
		"warranty of MERCHANTABILITY or FITNESS",
		"FOR A PARTICULAR PURPOSE.",
		"",
		"See LICENSE.txt on the SD card. It",
		"includes atari800 (GPL 2 or later),",
		"Circle (GPL 3), BMC64 code (Apache 2.0",
		"/ GPL 3) and Altirra's free ROMs.",
		"",
		"Other licences and notices are in the",
		"licenses folder on the SD card. The",
		"Wi-Fi firmware's are in firmware.",
		NULL
	};
	info_screen("Licence", lines);
}

/* ---- Network ---------------------------------------------------------------- */

/* The first network in wpa_supplicant.conf, as the web UI and BMC64 write it. */
static char wifi_ssid[33], wifi_psk[64], wifi_country[3];

static void copy_quoted(char *dst, size_t size, const char *src)
{
	const char *end;
	if (*src == '"')
		src++;
	end = strchr(src, '"');
	if (end == NULL)
		end = src + strcspn(src, "\r\n");
	if ((size_t) (end - src) >= size)
		end = src + size - 1;
	memcpy(dst, src, end - src);
	dst[end - src] = '\0';
}

/* The menus show strings as UTF-8, with bytes that aren't valid UTF-8 taken
   as Latin-1 (src/patches/atari800_ui_basic_utf8.diff). Returns how many
   bytes the character at s takes, by the same rules. */
static int char_bytes(const char *s)
{
	const unsigned char *p = (const unsigned char *) s;
	int len, i;
	if (p[0] >= 0xc2 && p[0] <= 0xdf)
		len = 2;
	else if (p[0] >= 0xe0 && p[0] <= 0xef)
		len = 3;
	else if (p[0] >= 0xf0 && p[0] <= 0xf4)
		len = 4;
	else
		return 1;
	for (i = 1; i < len; i++)
		if ((p[i] & 0xc0) != 0x80)
			return 1;
	/* overlong forms, surrogates and code points past U+10FFFF */
	if ((p[0] == 0xe0 && p[1] < 0xa0) || (p[0] == 0xed && p[1] >= 0xa0)
	    || (p[0] == 0xf0 && p[1] < 0x90) || (p[0] == 0xf4 && p[1] >= 0x90))
		return 1;
	return len;
}

/* Copies the first width characters (not bytes) of src, padded with spaces
   to width characters if pad is set. size must allow 4 bytes a character. */
static void copy_chars(char *dst, size_t size, const char *src, int width, int pad)
{
	char *end = dst + size - 1;
	for (; width > 0 && *src != '\0'; width--) {
		int n = char_bytes(src);
		if (dst + n > end)
			break;
		memcpy(dst, src, n);
		dst += n;
		src += n;
	}
	for (; pad && width > 0 && dst < end; width--)
		*dst++ = ' ';
	*dst = '\0';
}

static void read_wifi_config(void)
{
	char path[FILENAME_MAX], line[160];
	FILE *f;
	wifi_ssid[0] = wifi_psk[0] = '\0';
	strcpy(wifi_country, "US");
	Util_catpath(path, BMA_SdRoot(), WPA_CONFIG);
	f = fopen(path, "r");
	if (f == NULL)
		return;
	while (fgets(line, sizeof(line), f) != NULL) {
		char *p = line + strspn(line, " \t");
		if (strncmp(p, "country=", 8) == 0)
			copy_quoted(wifi_country, sizeof(wifi_country), p + 8);
		else if (strncmp(p, "ssid=", 5) == 0 && wifi_ssid[0] == '\0')
			copy_quoted(wifi_ssid, sizeof(wifi_ssid), p + 5);
		else if (strncmp(p, "psk=", 4) == 0 && wifi_psk[0] == '\0')
			copy_quoted(wifi_psk, sizeof(wifi_psk), p + 4);
	}
	fclose(f);
}

static int write_wifi_config(void)
{
	char path[FILENAME_MAX];
	FILE *f;
	Util_catpath(path, BMA_SdRoot(), WPA_CONFIG);
	f = fopen(path, "w");
	if (f == NULL)
		return FALSE;
	fprintf(f, "country=%s\n\nnetwork={\n\tssid=\"%s\"\n", wifi_country, wifi_ssid);
	if (wifi_psk[0] != '\0')
		fprintf(f, "\tpsk=\"%s\"\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else
		fprintf(f, "\tkey_mgmt=NONE\n");
	fprintf(f, "}\n");
	return fclose(f) == 0;
}

static void edit_wifi(const char *title, char *value, int size)
{
	char text[64];
	Util_strlcpy(text, value, sizeof(text));
	if (UI_driver->fEditString(title, text, size)) {
		Util_strlcpy(value, text, size);
		if (write_wifi_config())
			reboot_needed = TRUE;
		else
			UI_driver->fMessage("Cannot write " WPA_CONFIG, 1);
	}
}

static int compare_signal(const void *a, const void *b)
{
	return ((const struct host_wifi_ap *) b)->signal - ((const struct host_wifi_ap *) a)->signal;
}

/* Wi-Fi is off: offers to switch to it and reboot, after which a scan
   works. */
static void offer_wifi_reboot(void)
{
	enum { W_YES, W_NO };
	static UI_tMenuItem items[] = {
		UI_MENU_LABEL("Scanning needs Wi-Fi switched on,"),
		UI_MENU_LABEL("which takes a reboot. Then come back"),
		UI_MENU_LABEL("here and scan again."),
		UI_MENU_LABEL(""),
		UI_MENU_ACTION(W_YES, "Switch to Wi-Fi and Reboot"),
		UI_MENU_ACTION(W_NO, "Cancel"),
		UI_MENU_END
	};
	if (UI_driver->fSelect("Wi-Fi is Off", 0, W_YES, items, NULL) == W_YES) {
		BMA_MenuSaveSetting("network", "wifi");
		power(0);
	}
}

/* Scans for Wi-Fi networks and lets one be chosen, which becomes the Wi-Fi
   network. Returns 1 if it was chosen, 2 if it also needs a password, or 0
   if nothing changed. */
static int scan_wifi(void)
{
	enum { MAX_APS = 20 };
	static struct host_wifi_ap aps[MAX_APS];
	static char lines[MAX_APS][128];
	static UI_tMenuItem items[MAX_APS + 3];
	int n, i, chosen;

	UI_driver->fMessage("Scanning for Wi-Fi networks...", 0);
	n = host_wifi_scan(aps, MAX_APS);
	if (n < 0) {
		offer_wifi_reboot();
		return FALSE;
	}
	if (n == 0) {
		UI_driver->fMessage("No Wi-Fi networks found", 1);
		return FALSE;
	}
	qsort(aps, n, sizeof(aps[0]), compare_signal);

	items[0].flags = UI_ITEM_ACTION;
	items[0].retval = -1;
	items[0].prefix = NULL;
	items[0].item = "Network                   Lock Signal";
	items[0].suffix = NULL;
	for (i = 0; i < n; i++) {
		char name[25 * 4 + 1];
		copy_chars(name, sizeof(name), aps[i].ssid, 25, TRUE);
		snprintf(lines[i], sizeof(lines[i]), "%s %-4s %4ddBm",
		         name, aps[i].secure ? "Yes" : "", aps[i].signal);
		items[i + 1].flags = UI_ITEM_ACTION;
		items[i + 1].retval = i;
		items[i + 1].prefix = NULL;
		items[i + 1].item = lines[i];
		items[i + 1].suffix = NULL;
	}
	items[n + 1].flags = UI_ITEM_END;

	chosen = UI_driver->fSelect("Choose a Wi-Fi Network", 0, 0, items, NULL);
	if (chosen < 0 || chosen >= n)
		return FALSE;

	/* The password is entered on the Network page; an open network has
	   none, and the same network keeps the one it has. */
	if (!aps[chosen].secure)
		wifi_psk[0] = '\0';
	else if (strcmp(wifi_ssid, aps[chosen].ssid) != 0)
		wifi_psk[0] = '\0';
	Util_strlcpy(wifi_ssid, aps[chosen].ssid, sizeof(wifi_ssid));
	if (!write_wifi_config()) {
		UI_driver->fMessage("Cannot write " WPA_CONFIG, 1);
		return 0;
	}
	BMA_MenuSaveSetting("network", "wifi");
	reboot_needed = TRUE;
	return aps[chosen].secure && wifi_psk[0] == '\0' ? 2 : 1;
}

static int watching_clock;
static double next_clock_check;
static char clock_text[40];

int BMA_ClockMenuChanged(void)
{
	char text[sizeof(clock_text)];
	int minute, changed;
	unsigned retry;
	enum host_clock_state state;
	if (!watching_clock || host_time() < next_clock_check)
		return FALSE;
	next_clock_check = host_time() + 1.0;
	state = host_clock_status(&minute, &retry);
	if (minute >= 0)
		snprintf(text, sizeof(text), "Clock: %02d:%02d%s", minute / 60, minute % 60,
		         state == HOST_CLOCK_SYNCING ? " (syncing...)" : "");
	else if (state == HOST_CLOCK_IDLE && retry)
		snprintf(text, sizeof(text), "Clock: Not set (retry in %u min)", (retry + 59) / 60);
	else if (state == HOST_CLOCK_SYNCING)
		strcpy(text, "Clock: Syncing...");
	else
		strcpy(text, "Clock: Not set");
	changed = strcmp(clock_text, text) != 0;
	strcpy(clock_text, text);
	return changed;
}

static void network_menu(void)
{
	enum { N_DEVICE, N_SCAN, N_SSID, N_PASSWORD, N_COUNTRY, N_WEBUI, N_PIN, N_TIMEZONE, N_SYNC, N_REBOOT };
	static const char *const devices[] = {"off", "ethernet", "wifi", NULL};
	static const char *const device_names[] = {"Off", "Ethernet", "Wi-Fi", NULL};
	static char status[64], device[16], ssid[20 * 4 + 1], password[16], country[8], pin[12], tz[16];
	static UI_tMenuItem items[] = {
		UI_MENU_LABEL(status),
		UI_MENU_LABEL(""),
		UI_MENU_ACTION_PREFIX(N_DEVICE, "Network: ", device),
		UI_MENU_SUBMENU(N_SCAN, "Scan for Wi-Fi Networks"),
		UI_MENU_ACTION_PREFIX(N_SSID, "Wi-Fi Network: ", ssid),
		UI_MENU_ACTION_PREFIX(N_PASSWORD, "Wi-Fi Password: ", password),
		UI_MENU_ACTION_PREFIX(N_COUNTRY, "Wi-Fi Country: ", country),
		UI_MENU_CHECK(N_WEBUI, "Web UI"),
		UI_MENU_ACTION_PREFIX(N_PIN, "Web UI PIN: ", pin),
		UI_MENU_ACTION_PREFIX(N_TIMEZONE, "Time Zone: ", tz),
		UI_MENU_LABEL(""),
		UI_MENU_LABEL(clock_text),
		UI_MENU_ACTION(N_SYNC, "Sync Time Now"),
		UI_MENU_LABEL(""),
		UI_MENU_LABEL("Changes apply after a reboot."),
		UI_MENU_ACTION(N_REBOOT, "Reboot Now"),
		UI_MENU_END
	};
	int option = N_DEVICE;

	for (;;) {
		int device_index = BMA_MenuValueIndex(devices, host_option("network", "off"));
		int minutes = host_option_int("timezone", 0);
		const char *webui_pin = host_option("webui_pin", "");

		read_wifi_config();
		network_line(status, sizeof(status));
		Util_strlcpy(device, device_names[device_index], sizeof(device));
		copy_chars(ssid, sizeof(ssid), wifi_ssid[0] ? wifi_ssid : "(none)", 20, FALSE);
		Util_strlcpy(password, wifi_psk[0] ? "********" : "(none)", sizeof(password));
		Util_strlcpy(country, wifi_country, sizeof(country));
		Util_strlcpy(pin, webui_pin[0] ? webui_pin : "(none)", sizeof(pin));
		if (minutes == 0)
			strcpy(tz, "UTC");
		else
			snprintf(tz, sizeof(tz), "UTC%+d", minutes / 60);
		items[7].flags = BMA_MenuCheckFlags(BMA_MenuSettingOn("webui", TRUE));

		int selection_type;
		watching_clock = TRUE;
		next_clock_check = 0;
		BMA_ClockMenuChanged();
		do {
			selection_type = 0;
			option = UI_driver->fSelect("Network", 0, option, items, &selection_type);
		} while (selection_type == UI_BASIC_USER_REFRESH && option >= 0);
		watching_clock = FALSE;
		switch (option) {
		case N_DEVICE: {
			int i = BMA_MenuChoose("Network", device_names, device_index);
			if (i >= 0 && i != device_index) {
				BMA_MenuSaveSetting("network", devices[i]);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_SCAN:
			/* Next, the password, if the network needs one. */
			if (scan_wifi() == 2)
				option = N_PASSWORD;
			break;
		case N_SSID:
			edit_wifi("Wi-Fi network name", wifi_ssid, sizeof(wifi_ssid));
			break;
		case N_PASSWORD:
			wifi_psk[0] = '\0';
			edit_wifi("Wi-Fi password (blank: none)", wifi_psk, sizeof(wifi_psk));
			break;
		case N_COUNTRY:
			edit_wifi("Two letter country code", wifi_country, sizeof(wifi_country));
			break;
		case N_WEBUI:
			BMA_MenuSaveSetting("webui", BMA_MenuSettingOn("webui", TRUE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case N_PIN: {
			char text[9];
			Util_strlcpy(text, webui_pin, sizeof(text));
			if (UI_driver->fEditString("Web UI PIN (blank: none)", text, sizeof(text))) {
				BMA_MenuSaveSetting("webui_pin", text);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_TIMEZONE: {
			static char labels[27][8];
			static const char *zones[28];
			int h, current = 12;
			for (h = -12; h <= 14; h++) {
				if (h == 0)
					strcpy(labels[h + 12], "UTC");
				else
					snprintf(labels[h + 12], sizeof(labels[0]), "UTC%+d", h);
				zones[h + 12] = labels[h + 12];
				if (h * 60 == minutes)
					current = h + 12;
			}
			zones[27] = NULL;
			h = BMA_MenuChoose("Time Zone", zones, current);
			if (h >= 0 && h != current) {
				BMA_MenuSaveSettingInt("timezone", (h - 12) * 60);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_SYNC: {
			int minute;
			unsigned retry;
			switch (host_clock_status(&minute, &retry)) {
			case HOST_CLOCK_IDLE:
				host_clock_sync();
				break;
			case HOST_CLOCK_OFF:
				UI_driver->fMessage("Networking is off.", 1);
				break;
			case HOST_CLOCK_WAITING:
				UI_driver->fMessage("Waiting for the network.", 1);
				break;
			case HOST_CLOCK_SYNCING:
				UI_driver->fMessage("Clock sync already in progress.", 1);
				break;
			}
			break;
		}
		case N_REBOOT:
			power(0);
			return;
		default:
			return;
		}
	}
}

/* ---- Video mode ---------------------------------------------------------------- */

#define VIDEO_CONFIG "video.txt"

/* The Mode list: PAL and NTSC at 720p and 1080p, and on composite where
   the board has it (the Pi 0 to 3 and Pi 4 B); only PAL and NTSC where the
   display's size can't be chosen (the Pi 5 without video_driver=kms).
   Entries: even PAL, odd NTSC; 2 and 3 1080p; 4 and 5 composite. */
#define MODE_COMPOSITE 4
static const char *const modes_sized[] = {
	"PAL   720p 50Hz", "NTSC  720p 60Hz", "PAL  1080p 50Hz", "NTSC 1080p 60Hz", NULL
};
static const char *const modes_composite[] = {
	"PAL   720p 50Hz", "NTSC  720p 60Hz", "PAL  1080p 50Hz", "NTSC 1080p 60Hz",
	"PAL  Composite 50Hz", "NTSC Composite 60Hz", NULL
};
static const char *const modes_unsized[] = {"PAL  50Hz", "NTSC 60Hz", NULL};

static int mode_sizes(void)
{
	return (host_display_caps() & (HOST_DISPLAY_SIZE | HOST_DISPLAY_CONFIG)) != 0;
}

static const char *const *mode_list(void)
{
	if (host_display_caps() & HOST_DISPLAY_COMPOSITE)
		return modes_composite;
	return mode_sizes() ? modes_sized : modes_unsized;
}

/* Is the display the composite output? The firmware's composite modes are
   720x576 (PAL) and 720x480 (NTSC). */
static int mode_on_composite(void)
{
	int w, h;
	host_display_size(&w, &h);
	return (host_display_caps() & HOST_DISPLAY_COMPOSITE)
	    && w == 720 && (h == 576 || h == 480);
}

/* The entry for the Atari's TV system and the display now. */
static int mode_current(void)
{
	int w, h;
	int ntsc = Atari800_tv_mode == Atari800_TV_NTSC;
	host_display_size(&w, &h);
	if (mode_on_composite())
		return MODE_COMPOSITE + ntsc;
	return mode_sizes() && h == 1080 ? 2 + ntsc : ntsc;
}

/* An entry chosen that the display takes on at the next boot, or -1. */
static int mode_pending = -1;

static int mode_shown(void)
{
	return mode_pending >= 0 ? mode_pending : mode_current();
}

static int mode_legacy(void);

/* Entry I of the list without its alignment; "Legacy" while config.txt
   sets the mode. Returns the end of the text. */
static char *entry_text(int i, char *text, size_t size)
{
	const char *p = mode_list()[i];
	char *end = text + size - 1;
	if (mode_legacy()) {
		Util_strlcpy(text, "Legacy", size);
		return text + strlen(text);
	}
	for (; *p != '\0' && text < end; p++)
		if (*p != ' ' || p[1] != ' ')
			*text++ = *p;
	*text = '\0';
	return text;
}

/* The entry for the Video menu, marked when it waits for a reboot. */
static void mode_text(char *text, size_t size)
{
	char *end = entry_text(mode_shown(), text, size);
	if (mode_pending >= 0 && !mode_legacy())
		Util_strlcpy(end, " (reboot)", size - (end - text));
}

/* The entry for PAL or NTSC and a "resolution" setting ("1280x720",
   "1920x1080", "composite"); any other keeps the size and output shown
   now. */
static int mode_entry(int ntsc, const char *resolution)
{
	int shown = mode_shown();
	if (!mode_sizes())
		return ntsc;
	if (strcmp(resolution, "composite") == 0 && (host_display_caps() & HOST_DISPLAY_COMPOSITE))
		return MODE_COMPOSITE + ntsc;
	if (strcmp(resolution, "1920x1080") == 0)
		return 2 + ntsc;
	if (strcmp(resolution, "1280x720") == 0)
		return ntsc;
	return shown - shown % 2 + ntsc;
}

void BMA_MenuVideoModeText(int ntsc, const char *resolution, char *text, size_t size)
{
	entry_text(mode_entry(ntsc, resolution), text, size);
}

/* Saves entry I as the running profile's "tv" and "resolution". */
static void save_mode(int i)
{
	BMA_MenuSaveSetting("tv", i % 2 ? "ntsc" : "pal");
	if (mode_sizes())
		BMA_MenuSaveSetting("resolution", i >= MODE_COMPOSITE ? "composite"
		                    : i == 2 || i == 3 ? "1920x1080" : "1280x720");
}

void BMA_MenuSaveRunningMode(void)
{
	const char *resolution = host_option("resolution", "");
	int w, h;
	if (!mode_sizes() || mode_legacy() || strcmp(resolution, "1280x720") == 0
	    || strcmp(resolution, "1920x1080") == 0 || strcmp(resolution, "composite") == 0)
		return;
	host_display_size(&w, &h);
	if (mode_pending < 0 && !mode_on_composite() && h != 720 && h != 1080)
		return;
	BMA_MenuSaveSetting("resolution", mode_shown() >= MODE_COMPOSITE ? "composite"
	                    : mode_shown() == 2 || mode_shown() == 3 ? "1920x1080" : "1280x720");
}

/* video.txt as the menu writes it: hdmi_mode for both HDMI ports (720p
   unless LINES is 1080), sdtv_mode for the composite output, and with
   COMPOSITE the Pi 4's enable_tvout. It is the same as the card's video.txt
   for PAL 720p. */
static void video_config_text(char *text, size_t size, int ntsc, int lines, int composite)
{
	int mode = lines == 1080 ? (ntsc ? 16 : 31) : (ntsc ? 4 : 19);
	snprintf(text, size,
	        "# The video mode, written by the BMA800XL menu (Video, Mode) and\n"
	        "# included by config.txt. hdmi_mode: 19 is 720p 50 Hz, 4 is 720p\n"
	        "# 60 Hz, 31 is 1080p 50 Hz, 16 is 1080p 60 Hz (the Pi 5 ignores it).\n"
	        "# sdtv_mode (composite): 2 is PAL, 0 is NTSC; the Pi 4 B also needs\n"
	        "# enable_tvout=1 for composite.\n"
	        "hdmi_group=1\n"
	        "hdmi_mode=%d\n"
	        "[pi4]\n"
	        "hdmi_group:1=1\n"
	        "hdmi_mode:1=%d\n"
	        "%s"
	        "[all]\n"
	        "sdtv_mode=%d\n",
	        mode, mode, composite ? "enable_tvout=1\n" : "", ntsc ? 0 : 2);
}

static int write_video_config(int ntsc, int lines, int composite)
{
	char path[FILENAME_MAX], text[512];
	FILE *f;
	int ok;
	video_config_text(text, sizeof(text), ntsc, lines, composite);
	Util_catpath(path, BMA_SdRoot(), VIDEO_CONFIG);
	f = fopen(path, "w");
	if (f == NULL)
		return FALSE;
	ok = fputs(text, f) >= 0;
	return fclose(f) == 0 && ok;
}

/* The mode in video.txt when the menu wrote it: returns TRUE and sets
   NTSC, LINES and COMPOSITE. FALSE when it was edited by hand or isn't
   there (*MISSING set). */
static int read_video_config(int *ntsc, int *lines, int *composite, int *missing)
{
	char path[FILENAME_MAX], text[512], expected[512];
	FILE *f;
	size_t n;
	int i;
	Util_catpath(path, BMA_SdRoot(), VIDEO_CONFIG);
	f = fopen(path, "r");
	*missing = f == NULL;
	if (f == NULL)
		return FALSE;
	n = fread(text, 1, sizeof(text) - 1, f);
	fclose(f);
	text[n] = '\0';
	for (i = 0; i < 8; i++) {
		*ntsc = i & 1;
		*lines = i & 2 ? 1080 : 720;
		*composite = (i & 4) != 0;
		video_config_text(expected, sizeof(expected), *ntsc, *lines, *composite);
		if (strcmp(text, expected) == 0)
			return TRUE;
	}
	return FALSE;
}

/* Does config.txt have "include video.txt"? */
static int config_includes_video(void)
{
	char path[FILENAME_MAX], line[160];
	FILE *f;
	int found = FALSE;
	Util_catpath(path, BMA_SdRoot(), "config.txt");
	f = fopen(path, "r");
	if (f == NULL)
		return FALSE;
	while (!found && fgets(line, sizeof(line), f) != NULL) {
		char *p = line + strspn(line, " \t");
		if (strncmp(p, "include", 7) != 0 || (p[7] != ' ' && p[7] != '\t'))
			continue;
		p += 7 + strspn(p + 7, " \t");
		found = strncmp(p, VIDEO_CONFIG, strlen(VIDEO_CONFIG)) == 0
		     && strspn(p + strlen(VIDEO_CONFIG), " \t\r\n") == strlen(p + strlen(VIDEO_CONFIG));
	}
	fclose(f);
	return found;
}

/* config.txt from before video.txt: it sets the display mode itself. */
static int mode_legacy(void)
{
	return (host_display_caps() & HOST_DISPLAY_CONFIG) && !config_includes_video();
}

/* A line of config.txt (after any spaces) that video.txt now sets:
   hdmi_group, hdmi_mode (also :1), sdtv_mode or enable_tvout. */
static int is_video_setting(const char *line)
{
	static const char *const keys[] = {"hdmi_group", "hdmi_mode", "sdtv_mode", "enable_tvout", NULL};
	size_t n = strcspn(line, ":= \t\r\n");
	int i;
	for (i = 0; keys[i] != NULL; i++)
		if (strlen(keys[i]) == n && strncmp(line, keys[i], n) == 0 && line[n] != '\0')
			return TRUE;
	return FALSE;
}

/* Moves the video mode out of a legacy config.txt: its video settings are
   commented out and "include video.txt" takes the first one's place, or
   goes at the end under [all] if that one is in a section such as [pi4].
   The old file is kept as config.txt.bak. */
static int move_video_config(void)
{
	enum { MAX = 16384 };
	static char old[MAX], out[2 * MAX + 256];
	static const char include[] = "include " VIDEO_CONFIG;
	char path[FILENAME_MAX], bak[FILENAME_MAX];
	const char *nl, *p;
	char *o = out;
	size_t n;
	int in_all = TRUE, inserted = FALSE, ok;
	FILE *f;

	Util_catpath(path, BMA_SdRoot(), "config.txt");
	Util_catpath(bak, BMA_SdRoot(), "config.txt.bak");
	f = fopen(path, "rb");
	if (f == NULL)
		return FALSE;
	n = fread(old, 1, MAX, f);
	fclose(f);
	if (n == 0 || n >= MAX)
		return FALSE;
	old[n] = '\0';
	nl = strstr(old, "\r\n") != NULL ? "\r\n" : "\n";

	for (p = old; *p != '\0';) {
		const char *end = strchr(p, '\n');
		size_t len = end != NULL ? (size_t) (end - p) + 1 : strlen(p);
		const char *q = p + strspn(p, " \t");
		if (*q == '[')
			in_all = strncmp(q, "[all]", 5) == 0;
		if (is_video_setting(q)) {
			if (!inserted && in_all) {
				o += sprintf(o, "%s%s", include, nl);
				inserted = TRUE;
			}
			*o++ = '#';
		}
		memcpy(o, p, len);
		o += len;
		p += len;
	}
	if (!inserted) {
		if (o > out && o[-1] != '\n')
			o += sprintf(o, "%s", nl);
		o += sprintf(o, "%s[all]%s%s%s", nl, nl, include, nl);
	}

	f = fopen(bak, "wb");
	if (f == NULL)
		return FALSE;
	ok = fwrite(old, 1, n, f) == n;
	if (fclose(f) != 0 || !ok)
		return FALSE;
	f = fopen(path, "wb");
	if (f == NULL)
		return FALSE;
	ok = fwrite(out, 1, o - out, f) == (size_t) (o - out);
	return fclose(f) == 0 && ok;
}

/* Puts a profile's mode in video.txt for the next boot (switching
   profile): mode_entry's for NTSC and RESOLUTION. Nothing changes when config.txt doesn't include video.txt or video.txt
   was edited by hand. Returns FALSE if it can't be written. */
int BMA_MenuVideoMode(int ntsc, const char *resolution)
{
	int i = mode_entry(ntsc, resolution);
	int old_ntsc, old_lines, old_composite, missing;
	int lines, composite, w, h;
	if (!config_includes_video())
		return TRUE;
	if (!read_video_config(&old_ntsc, &old_lines, &old_composite, &missing) && !missing) {
		Log_print("video.txt edited by hand: left as it is");
		return TRUE;
	}
	host_display_size(&w, &h);
	lines = !mode_sizes() ? h : i == 2 || i == 3 ? 1080 : 720;
	composite = i >= MODE_COMPOSITE;
	if (!missing && old_ntsc == ntsc && old_lines == lines && old_composite == composite)
		return TRUE;
	if (!write_video_config(ntsc, lines, composite))
		return FALSE;
	mode_pending = i;
	return TRUE;
}

/* Before the first change on a legacy config.txt: Continue or Cancel. */
static int confirm_legacy(void)
{
	enum { L_CONTINUE, L_CANCEL };
	static UI_tMenuItem items[] = {
		UI_MENU_LABEL("Your config.txt sets the display"),
		UI_MENU_LABEL("mode directly (legacy behaviour)."),
		UI_MENU_LABEL(""),
		UI_MENU_LABEL("Changing it moves the mode to"),
		UI_MENU_LABEL("video.txt, the new behaviour."),
		UI_MENU_LABEL(""),
		UI_MENU_ACTION(L_CONTINUE, "Continue"),
		UI_MENU_ACTION(L_CANCEL, "Cancel"),
		UI_MENU_END
	};
	return UI_driver->fSelect("Legacy config.txt", 0, L_CONTINUE, items, NULL) == L_CONTINUE;
}

/* The display changes at the next boot: Reboot Now (returns TRUE) or
   Later. */
static int offer_mode_reboot(void)
{
	enum { R_NOW, R_LATER };
	static UI_tMenuItem items[] = {
		UI_MENU_LABEL("The display changes to this mode"),
		UI_MENU_LABEL("after a reboot."),
		UI_MENU_LABEL(""),
		UI_MENU_ACTION(R_NOW, "Reboot Now"),
		UI_MENU_ACTION(R_LATER, "Later"),
		UI_MENU_END
	};
	if (UI_driver->fSelect("Reboot?", 0, R_NOW, items, NULL) != R_NOW)
		return FALSE;
	power(0);
	return TRUE;
}

/* PAL or NTSC, and the display's size. The Atari is switched at once (a
   cold start, as atari800's System Settings), and the display with it
   where the host can. Otherwise video.txt sets the display at the next
   boot, and a reboot is offered there and then. Returns TRUE if it is
   rebooting. */
static int mode_menu(void)
{
	int caps = host_display_caps();
	int sizes = mode_sizes();
	int shown = mode_shown();
	int ntsc = Atari800_tv_mode == Atari800_TV_NTSC;
	int on_composite = mode_on_composite();
	int legacy = mode_legacy();
	int w, h, i, new_ntsc, new_lines, new_composite, resized;

	if (legacy && !confirm_legacy())
		return FALSE;
	host_display_size(&w, &h);
	i = BMA_MenuChoose("Video Mode", mode_list(), shown);
	if (i < 0)
		return FALSE;
	/* A display that is neither 720p, 1080p nor composite matches no entry.
	   A legacy config.txt is moved even for the entry shown. */
	if (i == shown && !legacy && (mode_pending >= 0 || !sizes || on_composite
	                              || h == 720 || h == 1080)) {
		save_mode(i);
		return FALSE;
	}
	new_ntsc = i % 2;
	new_composite = i >= MODE_COMPOSITE;
	new_lines = !sizes ? h : i == 2 || i == 3 ? 1080 : 720;

	if (!write_video_config(new_ntsc, new_lines, new_composite)) {
		UI_driver->fMessage("Cannot write " VIDEO_CONFIG, 1);
		return FALSE;
	}
	if (legacy && !move_video_config()) {
		UI_driver->fMessage("Cannot update config.txt", 1);
		return FALSE;
	}
	save_mode(i);
	if (new_ntsc != ntsc) {
		Atari800_SetTVMode(new_ntsc ? Atari800_TV_NTSC : Atari800_TV_PAL);
		Atari800_InitialiseMachine();
	}
	/* Only when something changes now: the TV system, or the Pi 5's size. */
	if (new_ntsc != ntsc || (caps & HOST_DISPLAY_SIZE))
		BMA_DisplayModeChanged();

	/* Between HDMI and composite, between 720p and 1080p, or a refresh rate
	   that doesn't match the Atari's yet: the firmware sets it at boot. */
	resized = !on_composite && !new_composite && (h == 720 || h == 1080) && h != new_lines;
	mode_pending = -1;
	if ((caps & HOST_DISPLAY_CONFIG)
	    && (new_composite != on_composite || resized || !BMA_DisplayMatchesAtari())) {
		if (config_includes_video()) {
			mode_pending = i;
			return offer_mode_reboot();
		}
		UI_driver->fMessage("config.txt needs: include " VIDEO_CONFIG, 1);
	}
	return FALSE;
}

/* ---- Video and sound ---------------------------------------------------------- */

static void video_menu(void)
{
	enum { V_MODE, V_LOCK, V_BORDER, V_SHADER, V_CURVATURE, V_SMOOTH };
	static const char *const locks[] = {"auto", "on", "off", NULL};
	static const char *const lock_names[] = {"Automatic", "On", "Off", NULL};
	static const char *const borders[] = {"normal", "none", "full", NULL};
	static const char *const border_names[] = {"Normal", "None", "Full", NULL};
	static char display[40], mode[32], lock[16], border[16];
	static UI_tMenuItem items[] = {
		UI_MENU_LABEL(display),
		UI_MENU_ACTION_PREFIX(V_MODE, "Mode: ", mode),
		UI_MENU_LABEL(""),
		UI_MENU_ACTION_PREFIX(V_LOCK, "Frames Locked to Display: ", lock),
		UI_MENU_ACTION_PREFIX(V_BORDER, "Border: ", border),
		UI_MENU_CHECK(V_SHADER, "CRT Shader (reboot)"),
		UI_MENU_CHECK(V_CURVATURE, "CRT Curvature (reboot)"),
		UI_MENU_CHECK(V_SMOOTH, "Smooth Scaling (reboot)"),
		UI_MENU_END
	};
	int option = V_MODE;

	for (;;) {
		int w, h;
		int lock_index = BMA_MenuValueIndex(locks, host_option("vsync", "auto"));
		int border_index = BMA_MenuValueIndex(borders, host_option("border", "normal"));
		host_display_size(&w, &h);
		snprintf(display, sizeof(display), "Display: %dx%d, %.2f Hz", w, h, BMA_RefreshRate());
		Util_strlcpy(lock, lock_names[lock_index], sizeof(lock));
		Util_strlcpy(border, border_names[border_index], sizeof(border));
		mode_text(mode, sizeof(mode));
		items[5].flags = BMA_MenuCheckFlags(BMA_MenuSettingOn("crt_shader", FALSE));
		items[6].flags = BMA_MenuCheckFlags(BMA_MenuSettingOn("crt_curvature", FALSE));
		items[7].flags = BMA_MenuCheckFlags(BMA_MenuSettingOn("smooth", FALSE));

		option = UI_driver->fSelect("Video", 0, option, items, NULL);
		switch (option) {
		case V_MODE:
			if (mode_menu())
				return;
			break;
		case V_LOCK: {
			int i = BMA_MenuChoose("Frames Locked to Display", lock_names, lock_index);
			if (i >= 0) {
				BMA_MenuSaveSetting("vsync", locks[i]);
				BMA_VideoSettingsChanged();
			}
			break;
		}
		case V_BORDER: {
			int i = BMA_MenuChoose("Border", border_names, border_index);
			if (i >= 0) {
				BMA_MenuSaveSetting("border", borders[i]);
				BMA_VideoSettingsChanged();
			}
			break;
		}
		case V_SHADER:
			BMA_MenuSaveSetting("crt_shader", BMA_MenuSettingOn("crt_shader", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_CURVATURE:
			BMA_MenuSaveSetting("crt_curvature", BMA_MenuSettingOn("crt_curvature", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_SMOOTH:
			BMA_MenuSaveSetting("smooth", BMA_MenuSettingOn("smooth", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		default:
			return;
		}
	}
}

static void sound_menu(void)
{
	enum { S_OUTPUT, S_BUFFER };
	static const char *const outputs[] = {"auto", "hdmi", "headphones", NULL};
	static const char *const output_names[] = {"Automatic", "HDMI", "Headphones", NULL};
	static const char *const buffers[] = {"20", "40", "60", "80", "100", NULL};
	static const char *const buffer_names[] = {"20 ms", "40 ms", "60 ms", "80 ms", "100 ms", NULL};
	static char output[16], buffer[16];
	static UI_tMenuItem items[] = {
		UI_MENU_ACTION_PREFIX(S_OUTPUT, "Output (reboot): ", output),
		UI_MENU_ACTION_PREFIX(S_BUFFER, "Buffer (reboot): ", buffer),
		UI_MENU_LABEL(""),
		UI_MENU_LABEL("A longer buffer is safer, a"),
		UI_MENU_LABEL("shorter one has less delay."),
		UI_MENU_END
	};
	int option = S_OUTPUT;
	/* Only the buffers this board plays cleanly. */
	unsigned min_ms = host_sound_min_buffer_ms();
	int first = 0;
	while (buffers[first + 1] != NULL && (unsigned) atoi(buffers[first]) < min_ms)
		first++;

	for (;;) {
		const char *out = host_option("audio_out", "auto");
		int output_index = strcmp(out, "analog") == 0 ? 2 : BMA_MenuValueIndex(outputs, out);
		int buffer_index = BMA_MenuValueIndex(buffers + first, host_option("audio_buffer_ms", "40"));
		Util_strlcpy(output, output_names[output_index], sizeof(output));
		Util_strlcpy(buffer, buffer_names[first + buffer_index], sizeof(buffer));

		option = UI_driver->fSelect("Sound", 0, option, items, NULL);
		switch (option) {
		case S_OUTPUT: {
			int i = BMA_MenuChoose("Sound Output", output_names, output_index);
			if (i >= 0 && i != output_index) {
				BMA_MenuSaveSetting("audio_out", outputs[i]);
				reboot_needed = TRUE;
			}
			break;
		}
		case S_BUFFER: {
			int i = BMA_MenuChoose("Sound Buffer", buffer_names + first, buffer_index);
			if (i >= 0 && i != buffer_index) {
				BMA_MenuSaveSetting("audio_buffer_ms", buffers[first + i]);
				reboot_needed = TRUE;
			}
			break;
		}
		default:
			return;
		}
	}
}

/* ---- Hard disk -------------------------------------------------------------------- */

/* The ICD MIO or CSS Black Box (atari800's pbi_mio.c, pbi_bb.c), started
   with -mio or -bb (platform.c). The interface is a BMA800XL setting, "pbi"
   in bma800xl.cfg; the ROM and disk image are atari800's settings, kept in
   atari800.cfg. Returns TRUE to go back to the Atari (Black Box Button). */
static int hard_disk_menu(void)
{
	enum { H_INTERFACE, H_ROM, H_DISK, H_BUTTON, H_REBOOT };
	static const char *const interfaces[] = {"off", "mio", "bb", NULL};
	static const char *const interface_names[] = {"Off", "ICD MIO", "CSS Black Box", NULL};
	static char interface[16], rom[FILENAME_MAX], disk[FILENAME_MAX];
	static UI_tMenuItem items[] = {
		UI_MENU_ACTION_PREFIX(H_INTERFACE, "Interface (reboot): ", interface),
		UI_MENU_FILESEL_PREFIX(H_ROM, "ROM: ", rom),
		UI_MENU_FILESEL_PREFIX(H_DISK, "Disk Image: ", disk),
		UI_MENU_ACTION(H_BUTTON, "Black Box Button"),
		UI_MENU_LABEL(""),
		UI_MENU_LABEL("Changes apply after a reboot."),
		UI_MENU_ACTION(H_REBOOT, "Reboot Now"),
		UI_MENU_END
	};
	int option = H_INTERFACE;

	for (;;) {
		int index = BMA_MenuValueIndex(interfaces, host_option("pbi", "off"));
		int mio = index == 1;
		const char *rom_name = mio ? PBI_MIO_RomFilename() : PBI_BB_RomFilename();
		const char *disk_name = mio ? PBI_MIO_DiskFilename() : PBI_BB_DiskFilename();
		char path[FILENAME_MAX];

		Util_strlcpy(interface, interface_names[index], sizeof(interface));
		Util_strlcpy(rom, rom_name[0] != '\0' ? rom_name : "None", sizeof(rom));
		Util_strlcpy(disk, !Util_filenamenotset(disk_name) ? disk_name : "None", sizeof(disk));
		items[1].prefix = mio ? "MIO ROM: " : "Black Box ROM: ";
		items[1].flags = index != 0 ? UI_ITEM_FILESEL : UI_ITEM_HIDDEN;
		items[2].flags = index != 0 ? UI_ITEM_FILESEL : UI_ITEM_HIDDEN;
		/* Only while the Black Box is running. */
		items[3].flags = PBI_BB_enabled ? UI_ITEM_ACTION : UI_ITEM_HIDDEN;

		option = UI_driver->fSelect("Hard Disk", 0, option, items, NULL);
		switch (option) {
		case H_INTERFACE: {
			int i = BMA_MenuChoose("Hard Disk Interface", interface_names, index);
			if (i >= 0 && i != index) {
				BMA_MenuSaveSetting("pbi", interfaces[i]);
				BMA_HardDiskChanged();
				reboot_needed = TRUE;
			}
			break;
		}
		case H_ROM:
		case H_DISK: {
			const char *current = option == H_ROM ? rom_name : disk_name;
			Util_strlcpy(path, Util_filenamenotset(current) ? "" : current, sizeof(path));
			if (!UI_driver->fGetLoadFilename(path, UI_atari_files_dir, UI_n_atari_files_dir))
				break;
			if (mio)
				PBI_MIO_ReadConfig(option == H_ROM ? "MIO_ROM" : "MIO_SCSI_DISK", path);
			else
				PBI_BB_ReadConfig(option == H_ROM ? "BLACK_BOX_ROM" : "BB_SCSI_DISK", path);
			if (!CFG_WriteConfig())
				UI_driver->fMessage("Cannot save atari800.cfg", 1);
			BMA_HardDiskChanged();
			reboot_needed = TRUE;
			break;
		}
		case H_BUTTON:
			PBI_BB_Menu();
			return TRUE;
		case H_REBOOT:
			power(0);
			return FALSE;
		default:
			return FALSE;
		}
	}
}

/* ---- Logging -------------------------------------------------------------------- */

/* Where the log goes: changed at once, and kept in bma800xl-global.cfg. */
static void logging_menu(void)
{
	static const char *const values[] = {"off", "uart", "file"};
	static const char *const names[] = {
		"Off",
		"UART (serial port GPIO14/15)",
		"File (bma800xl.log and serial)",
		NULL
	};
	int current = host_log_destination();
	int i = BMA_MenuChoose("Logging", names, current);
	if (i < 0 || i == current)
		return;
	if (!host_set_log_destination(i)) {
		UI_driver->fMessage("Cannot open bma800xl.log", 1);
		return;
	}
	BMA_MenuSaveSetting("enable_logging", values[i]);
}

/* ---- Main menu ------------------------------------------------------------------ */

/* Disk Set at Boot: a disk set saved by Save Disk Set in atari800's Disk
   Management, mounted at power-on by platform.c. */
static void disk_set_menu(void)
{
	enum { D_SET, D_CLEAR };
	static char set[FILENAME_MAX];
	static UI_tMenuItem items[] = {
		UI_MENU_FILESEL_PREFIX(D_SET, "Disk Set: ", set),
		UI_MENU_ACTION(D_CLEAR, "Don't Use a Disk Set"),
		UI_MENU_LABEL(""),
		UI_MENU_LABEL("Save a set with Save Disk Set in"),
		UI_MENU_LABEL("Emulator Menu, Disk Management."),
		UI_MENU_LABEL("The disk set is loaded at power-on."),
		UI_MENU_END
	};
	int option = D_SET;

	for (;;) {
		const char *current = host_option("disk_set", "");
		char path[FILENAME_MAX];

		Util_strlcpy(set, current[0] != '\0' ? current : "None", sizeof(set));
		items[1].flags = current[0] != '\0' ? UI_ITEM_ACTION : UI_ITEM_HIDDEN;
		option = UI_driver->fSelect("Disk Set at Boot", 0, option, items, NULL);
		switch (option) {
		case D_SET:
			Util_strlcpy(path, current, sizeof(path));
			if (UI_driver->fGetLoadFilename(path, UI_saved_files_dir, UI_n_saved_files_dir))
				BMA_MenuSaveSetting("disk_set", path);
			break;
		case D_CLEAR:
			BMA_MenuSaveSetting("disk_set", "");
			option = D_SET;
			break;
		default:
			return;
		}
	}
}

/* Returns TRUE to go on to atari800's menu. */
static int main_menu(void)
{
	enum { M_EMULATOR, M_ABOUT, M_LICENCE, M_NETWORK, M_PROFILES, M_CONTROLLERS, M_VIDEO,
	       M_SOUND, M_HARD_DISK, M_DISK_SET, M_LOGGING, M_REBOOT, M_POWER_OFF, M_BACK };
	static const char *const logging_names[] = {"Off", "UART", "File", NULL};
	static char machine[64], network[64], logging[8], profile[PROFILES_MAX_NAME_LEN + 1];
	static UI_tMenuItem items[] = {
		UI_MENU_LABEL(machine),
		UI_MENU_ACTION(M_ABOUT, "About BMA800XL"),
		UI_MENU_ACTION(M_LICENCE, "Licence"),
		UI_MENU_LABEL(""),
		UI_MENU_LABEL(network),
		UI_MENU_SUBMENU(M_NETWORK, "Network"),
		UI_MENU_LABEL(""),
		UI_MENU_SUBMENU_SUFFIX(M_PROFILES, "Profiles", profile),
		UI_MENU_LABEL(""),
		UI_MENU_SUBMENU(M_EMULATOR, "Emulator Menu (atari800)"),
		UI_MENU_SUBMENU(M_CONTROLLERS, "Controllers"),
		UI_MENU_SUBMENU(M_VIDEO, "Video"),
		UI_MENU_SUBMENU(M_SOUND, "Sound"),
		UI_MENU_SUBMENU(M_HARD_DISK, "Hard Disk"),
		UI_MENU_SUBMENU(M_DISK_SET, "Disk Set at Boot"),
		UI_MENU_ACTION_PREFIX(M_LOGGING, "Logging: ", logging),
		UI_MENU_LABEL(""),
		UI_MENU_ACTION(M_REBOOT, "Reboot"),
		UI_MENU_ACTION(M_POWER_OFF, "Shut Down"),
		UI_MENU_ACTION_ACCEL(M_BACK, "Back to Atari", "Esc"),
		UI_MENU_END
	};
	static int option = M_EMULATOR;

	for (;;) {
		machine_line(machine, sizeof(machine));
		network_line(network, sizeof(network));
		Util_strlcpy(logging, logging_names[host_log_destination()], sizeof(logging));
		Util_strlcpy(profile, profiles_running()->name, sizeof(profile));
		option = UI_driver->fSelect("BMA800XL " BMA800XL_VERSION, 0, option, items, NULL);
		switch (option) {
		case M_EMULATOR:
			return TRUE;
		case M_ABOUT:
			about();
			break;
		case M_LICENCE:
			licence();
			break;
		case M_NETWORK:
			network_menu();
			break;
		case M_PROFILES:
			if (BMA_MenuProfiles()) {
				power(0);
				return FALSE;
			}
			break;
		case M_CONTROLLERS:
			if (BMA_MenuControllers())
				reboot_needed = TRUE;
			break;
		case M_VIDEO:
			video_menu();
			break;
		case M_SOUND:
			sound_menu();
			break;
		case M_HARD_DISK:
			if (hard_disk_menu()) {
				option = M_EMULATOR;
				return FALSE;
			}
			break;
		case M_DISK_SET:
			disk_set_menu();
			break;
		case M_LOGGING:
			logging_menu();
			break;
		case M_REBOOT:
			power(0);
			return FALSE;
		case M_POWER_OFF:
			power(1);
			return FALSE;
		default:
			option = M_EMULATOR;
			return FALSE;
		}
		/* Alt+letter: one of atari800's menus. */
		if (UI_alt_function >= 0)
			return TRUE;
		/* A request from a submenu (Reboot Now) or the web UI. */
		if (BMA_MenuRequests())
			return FALSE;
	}
}

/* Offers a reboot when settings changed that need one. */
static void offer_reboot(void)
{
	enum { R_NOW, R_LATER };
	static UI_tMenuItem items[] = {
		UI_MENU_LABEL("Some changes take effect only"),
		UI_MENU_LABEL("after a reboot."),
		UI_MENU_LABEL(""),
		UI_MENU_ACTION(R_NOW, "Reboot Now"),
		UI_MENU_ACTION(R_LATER, "Later"),
		UI_MENU_END
	};
	if (!reboot_needed)
		return;
	reboot_needed = FALSE;
	if (UI_driver->fSelect("Reboot?", 0, R_NOW, items, NULL) == R_NOW)
		power(0);
}

int BMA_Menu(void)
{
	int emulator_menu;

	Sound_Pause();
	UI_is_active = TRUE;
	UI_driver->fInit();

	emulator_menu = main_menu() || UI_alt_function >= 0;
	if (!emulator_menu)
		offer_reboot();

	UI_is_active = FALSE;
	/* Don't let the key that closed the menu reach the Atari. */
	while (PLATFORM_Keyboard() != AKEY_NONE)
		Atari800_Sync();
	Sound_Continue();
	return emulator_menu;
}
