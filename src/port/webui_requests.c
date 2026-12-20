/*
 * webui_requests.c - requests for the emulator from the web UI and the
 * power key: reboot, power off, cold start, autostart, screen capture,
 * inserting and ejecting media, and switching profile.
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
 * Moved from platform.c. bma_request_autostart() follows BMC64's
 * emu_autostart_interrupt(), the media queue its emu_media_interrupt()
 * (third_party/common/ui.c).
 */

#include "config.h"

#include <stdio.h>
#include <string.h>

#include "afile.h"
#include "atari.h"
#include "cartridge.h"
#include "cassette.h"
#include "cfg.h"
#include "log.h"
#include "pbi_bb.h"
#include "pbi_mio.h"
#include "sio.h"
#include "util.h"

#include "../host.h"
#include "bma800xl.h"
#include "media_request.h"
#include "profiles_atari.h"
#include "screen_capture_request.h"

/* ---- Requests from the web UI ----------------------------------------------- */

/* The web UI's server runs as a Circle task, which only runs when the
   emulator yields, so these are only ever set between emulation steps. They
   are acted on after the current frame, or, while a menu is open, by
   BMA_MenuRequests(). */
static volatile int request_power = -1;   /* 0 reboot, 1 power off */
static volatile int request_coldstart = FALSE;
static volatile int request_autostart = FALSE;
static int autostart_save = FALSE;
static char autostart_path[FILENAME_MAX];
static volatile int request_profile = FALSE;
static char profile_id[64];

enum {
	CAPTURE_IDLE, CAPTURE_QUEUED, CAPTURE_SAVING, CAPTURE_SAVED,
	CAPTURE_FAILED, CAPTURE_ABANDONED
};
static int web_capture_state;
static char web_capture_name[BMA_CAPTURE_FILENAME_MAX];

static int change_capture_state(int from, int to)
{
	return __atomic_compare_exchange_n(&web_capture_state, &from, to, FALSE,
	                                   __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

int bma_request_screen_capture(void)
{
	return change_capture_state(CAPTURE_IDLE, CAPTURE_QUEUED);
}

enum bma_capture_result bma_screen_capture_result(char name[BMA_CAPTURE_FILENAME_MAX], int timeout)
{
	for (;;) {
		int state = __atomic_load_n(&web_capture_state, __ATOMIC_ACQUIRE);
		if (state == CAPTURE_SAVED || state == CAPTURE_FAILED) {
			if (state == CAPTURE_SAVED)
				strcpy(name, web_capture_name);
			__atomic_store_n(&web_capture_state, CAPTURE_IDLE, __ATOMIC_RELEASE);
			return state == CAPTURE_SAVED ? BMA_CAPTURE_SAVED : BMA_CAPTURE_FAILED;
		}
		if (!timeout)
			return BMA_CAPTURE_PENDING;
		if (state == CAPTURE_IDLE || state == CAPTURE_ABANDONED ||
		    (state == CAPTURE_QUEUED && change_capture_state(state, CAPTURE_IDLE)) ||
		    (state == CAPTURE_SAVING && change_capture_state(state, CAPTURE_ABANDONED)))
			return BMA_CAPTURE_TIMED_OUT;
	}
}

/* The main loop starts a web UI screen capture: TRUE if one was asked for.
   BMA_WebCaptureDone() gives its result. */
int BMA_WebCaptureStart(void)
{
	return change_capture_state(CAPTURE_QUEUED, CAPTURE_SAVING);
}

void BMA_WebCaptureDone(int saved, const char *name)
{
	if (saved)
		strcpy(web_capture_name, name);
	if (!change_capture_state(CAPTURE_SAVING, saved ? CAPTURE_SAVED : CAPTURE_FAILED))
		__atomic_store_n(&web_capture_state, CAPTURE_IDLE, __ATOMIC_RELEASE);
}

void bma_request_power(int power_off)
{
	request_power = power_off ? 1 : 0;
}

/* Switches to profile ID (src/profiles/) and reboots, as the menu's Switch
   and Reboot. */
void bma_request_profile_switch(const char *id)
{
	Util_strlcpy(profile_id, id, sizeof(profile_id));
	request_profile = TRUE;
}

void bma_request_coldstart(void)
{
	request_coldstart = TRUE;
}

/* SAVE writes atari800.cfg once the file is started, so a cartridge is
   still in after a reboot. */
void bma_request_autostart(const char *path, int save)
{
	Util_strlcpy(autostart_path, path, sizeof(autostart_path));
	autostart_save = save;
	request_autostart = TRUE;
}


/* ---- Media requests from the web UI (media_request.h) ---------------------- */

#if SIO_MAX_DRIVES != BMA_MEDIA_DRIVES
#error "BMA_MEDIA_DRIVES must match atari800's SIO_MAX_DRIVES"
#endif

enum {
	MEDIA_DISK_INSERT, MEDIA_DISK_EJECT, MEDIA_DISK_OFF, MEDIA_CART_EJECT,
	MEDIA_TAPE_INSERT, MEDIA_TAPE_EJECT, MEDIA_HARD_DISK
};

struct media_request {
	int what;
	int drive;
	char path[BMA_MEDIA_PATH_MAX];
};

/* A ring with one writer, the web UI's server (its tasks run one at a time
   on core 0), and one reader, the emulator. The counters only go up. */
static struct media_request media_queue[BMA_MEDIA_QUEUE];
static unsigned media_queued;
static unsigned media_done;

/* What bma_media_get() reports: brought up to date by the emulator when
   the web UI asks, copied out under media_lock by the web UI. Tickets count
   the refreshes asked for and done; they only go up. */
static struct bma_media media_shown;
static int media_lock;
static unsigned media_wanted;
static unsigned media_filled;

static int queue_media(int what, int drive, const char *path)
{
	unsigned queued = __atomic_load_n(&media_queued, __ATOMIC_RELAXED);
	struct media_request *request;

	if (queued - __atomic_load_n(&media_done, __ATOMIC_ACQUIRE) >= BMA_MEDIA_QUEUE)
		return FALSE;
	request = &media_queue[queued % BMA_MEDIA_QUEUE];
	request->what = what;
	request->drive = drive;
	Util_strlcpy(request->path, path != NULL ? path : "", sizeof(request->path));
	__atomic_store_n(&media_queued, queued + 1, __ATOMIC_RELEASE);
	return TRUE;
}

int bma_request_disk_insert(int drive, const char *path)
{
	return drive >= 1 && drive <= BMA_MEDIA_DRIVES && queue_media(MEDIA_DISK_INSERT, drive, path);
}

int bma_request_disk_eject(int drive)
{
	return drive >= 1 && drive <= BMA_MEDIA_DRIVES && queue_media(MEDIA_DISK_EJECT, drive, NULL);
}

int bma_request_disk_off(int drive)
{
	return drive >= 1 && drive <= BMA_MEDIA_DRIVES && queue_media(MEDIA_DISK_OFF, drive, NULL);
}

/* SAVE is passed in the request's drive field. */
int bma_request_cart_eject(int save)
{
	return queue_media(MEDIA_CART_EJECT, save != 0, NULL);
}

int bma_request_tape_insert(const char *path)
{
	return queue_media(MEDIA_TAPE_INSERT, 0, path);
}

int bma_request_tape_eject(void)
{
	return queue_media(MEDIA_TAPE_EJECT, 0, NULL);
}

/* The interface is passed in the request's drive field. */
int bma_request_hard_disk(int interface, const char *path)
{
	return interface >= BMA_HDD_OFF && interface <= BMA_HDD_BB
	       && queue_media(MEDIA_HARD_DISK, interface, path);
}

/* ---- Hard disk ---- */

/* "pbi" in bma800xl.cfg, as the menu's Hard Disk page saves it. */
static const char *const hdd_values[] = {"off", "mio", "bb"};
static const char *const hdd_names[] = {"", "ICD MIO", "CSS Black Box"};

/* Set when the hard disk was changed, by the web UI or the menu. */
static int hdd_changed = FALSE;

void BMA_HardDiskChanged(void)
{
	hdd_changed = TRUE;
}

static int hdd_setting(void)
{
	const char *value = host_option("pbi", "off");
	return strcmp(value, "mio") == 0 ? BMA_HDD_MIO
	     : strcmp(value, "bb") == 0 ? BMA_HDD_BB : BMA_HDD_OFF;
}

static const char *hdd_disk(int interface)
{
	const char *disk = interface == BMA_HDD_MIO ? PBI_MIO_DiskFilename()
	                 : interface == BMA_HDD_BB ? PBI_BB_DiskFilename() : "";
	return Util_filenamenotset(disk) ? "" : disk;
}

static const char *hdd_rom(int interface)
{
	const char *rom = interface == BMA_HDD_MIO ? PBI_MIO_RomFilename()
	                : interface == BMA_HDD_BB ? PBI_BB_RomFilename() : "";
	return Util_filenamenotset(rom) ? "" : rom;
}

/* As hard_disk_menu() in menu.c: the interface in bma800xl.cfg, the disk
   image in atari800.cfg. */
static void set_hard_disk(int interface, const char *path)
{
	int changed = FALSE;

	if (interface != hdd_setting()) {
		if (!host_option_set("pbi", hdd_values[interface]) || !host_options_save()) {
			Log_print("Web UI: cannot save bma800xl.cfg");
			return;
		}
		changed = TRUE;
	}
	if (interface != BMA_HDD_OFF && path[0] != '\0' && strcmp(path, hdd_disk(interface)) != 0) {
		char disk[BMA_MEDIA_PATH_MAX];
		Util_strlcpy(disk, path, sizeof(disk));
		if (interface == BMA_HDD_MIO)
			PBI_MIO_ReadConfig("MIO_SCSI_DISK", disk);
		else
			PBI_BB_ReadConfig("BB_SCSI_DISK", disk);
		if (!CFG_WriteConfig())
			Log_print("Web UI: cannot save atari800.cfg");
		changed = TRUE;
	}
	if (changed) {
		hdd_changed = TRUE;
		if (interface == BMA_HDD_OFF)
			Log_print("Web UI: hard disk off, after a reboot");
		else
			Log_print("Web UI: hard disk %s %s, after a reboot", hdd_names[interface], hdd_disk(interface));
	}
}

static void lock_media(void)
{
	while (__atomic_exchange_n(&media_lock, 1, __ATOMIC_ACQUIRE))
		;
}

static void unlock_media(void)
{
	__atomic_store_n(&media_lock, 0, __ATOMIC_RELEASE);
}

unsigned bma_request_media(void)
{
	return __atomic_add_fetch(&media_wanted, 1, __ATOMIC_ACQ_REL);
}

/* Copies each path only as far as it goes. */
int bma_media_get(unsigned ticket, struct bma_media *media)
{
	int filled = (int) (__atomic_load_n(&media_filled, __ATOMIC_ACQUIRE) - ticket) >= 0;
	int i;

	lock_media();
	for (i = 0; i < BMA_MEDIA_DRIVES; i++) {
		media->drive_state[i] = media_shown.drive_state[i];
		Util_strlcpy(media->drive[i], media_shown.drive[i], sizeof(media->drive[i]));
	}
	media->cart_type = media_shown.cart_type;
	Util_strlcpy(media->cart_description, media_shown.cart_description, sizeof(media->cart_description));
	Util_strlcpy(media->cart, media_shown.cart, sizeof(media->cart));
	Util_strlcpy(media->cassette, media_shown.cassette, sizeof(media->cassette));
	media->hdd_interface = media_shown.hdd_interface;
	media->hdd_running = media_shown.hdd_running;
	Util_strlcpy(media->hdd_disk, media_shown.hdd_disk, sizeof(media->hdd_disk));
	Util_strlcpy(media->hdd_rom, media_shown.hdd_rom, sizeof(media->hdd_rom));
	media->hdd_reboot = media_shown.hdd_reboot;
	unlock_media();
	return filled;
}

static int disk_in(int i)
{
	return SIO_drive_status[i] == SIO_READ_ONLY || SIO_drive_status[i] == SIO_READ_WRITE;
}

/* Brings media_shown up to date. Only the emulator writes it, so it is
   compared without the lock, and the lock is only taken to change a field
   that differs. */
static void update_media(void)
{
	int type = CARTRIDGE_main.type;
	const char *path;
	int i;

	for (i = 0; i < BMA_MEDIA_DRIVES; i++) {
		int state = SIO_drive_status[i] == SIO_OFF ? BMA_DRIVE_OFF
		          : disk_in(i) ? BMA_DRIVE_INSERTED : BMA_DRIVE_EMPTY;
		path = disk_in(i) ? SIO_filename[i] : "";
		if (state != media_shown.drive_state[i] || strcmp(path, media_shown.drive[i]) != 0) {
			lock_media();
			media_shown.drive_state[i] = state;
			Util_strlcpy(media_shown.drive[i], path, sizeof(media_shown.drive[i]));
			unlock_media();
		}
	}

	if (type <= CARTRIDGE_NONE || type >= CARTRIDGE_TYPE_COUNT)
		type = CARTRIDGE_NONE;
	path = type != CARTRIDGE_NONE ? CARTRIDGE_main.filename : "";
	if (type != media_shown.cart_type || strcmp(path, media_shown.cart) != 0) {
		lock_media();
		media_shown.cart_type = type;
		Util_strlcpy(media_shown.cart_description,
		             type != CARTRIDGE_NONE && CARTRIDGES[type].description != NULL
		             ? CARTRIDGES[type].description : "",
		             sizeof(media_shown.cart_description));
		Util_strlcpy(media_shown.cart, path, sizeof(media_shown.cart));
		unlock_media();
	}

	path = CASSETTE_status != CASSETTE_STATUS_NONE ? CASSETTE_filename : "";
	if (strcmp(path, media_shown.cassette) != 0) {
		lock_media();
		Util_strlcpy(media_shown.cassette, path, sizeof(media_shown.cassette));
		unlock_media();
	}

	{
		int interface = hdd_setting();
		int running = PBI_MIO_enabled ? BMA_HDD_MIO : PBI_BB_enabled ? BMA_HDD_BB : BMA_HDD_OFF;
		const char *disk = hdd_disk(interface);
		const char *rom = hdd_rom(interface);
		if (interface != media_shown.hdd_interface || running != media_shown.hdd_running
		    || hdd_changed != media_shown.hdd_reboot || strcmp(disk, media_shown.hdd_disk) != 0
		    || strcmp(rom, media_shown.hdd_rom) != 0) {
			lock_media();
			media_shown.hdd_interface = interface;
			media_shown.hdd_running = running;
			Util_strlcpy(media_shown.hdd_disk, disk, sizeof(media_shown.hdd_disk));
			Util_strlcpy(media_shown.hdd_rom, rom, sizeof(media_shown.hdd_rom));
			media_shown.hdd_reboot = hdd_changed;
			unlock_media();
		}
	}
}

static void do_media_request(const struct media_request *request)
{
	int drive = request->drive;

	switch (request->what) {
	case MEDIA_DISK_INSERT:
		if (SIO_Mount(drive, request->path, FALSE))
			Log_print("Web UI: D%d: %s", drive, request->path);
		else
			Log_print("Web UI: D%d: cannot insert %s", drive, request->path);
		break;
	case MEDIA_DISK_EJECT:
		if (disk_in(drive - 1)) {
			Log_print("Web UI: D%d: ejected %s", drive, SIO_filename[drive - 1]);
			SIO_Dismount(drive);
		}
		break;
	case MEDIA_DISK_OFF:
		if (SIO_drive_status[drive - 1] != SIO_OFF) {
			if (disk_in(drive - 1))
				Log_print("Web UI: D%d: off, ejected %s", drive, SIO_filename[drive - 1]);
			else
				Log_print("Web UI: D%d: off", drive);
			SIO_DisableDrive(drive);
		}
		break;
	case MEDIA_CART_EJECT:
		if (CARTRIDGE_main.type != CARTRIDGE_NONE) {
			Log_print("Web UI: cartridge %s removed", CARTRIDGE_main.filename);
			CARTRIDGE_RemoveAutoReboot();
			if (drive && !CFG_WriteConfig())
				Log_print("Web UI: cannot save atari800.cfg");
		}
		break;
	case MEDIA_TAPE_INSERT:
		if (CASSETTE_Insert(request->path))
			Log_print("Web UI: cassette %s", request->path);
		else
			Log_print("Web UI: cannot insert cassette %s", request->path);
		break;
	case MEDIA_TAPE_EJECT:
		if (CASSETTE_status != CASSETTE_STATUS_NONE) {
			Log_print("Web UI: cassette %s ejected", CASSETTE_filename);
			CASSETTE_Remove();
		}
		break;
	case MEDIA_HARD_DISK:
		set_hard_disk(drive, request->path);
		break;
	}
}

/* Does the waiting requests, in order, then brings the record up to date
   if the web UI has asked since the last time. */
static void handle_media(void)
{
	unsigned done = media_done;
	unsigned wanted;

	while (done != __atomic_load_n(&media_queued, __ATOMIC_ACQUIRE)) {
		do_media_request(&media_queue[done % BMA_MEDIA_QUEUE]);
		__atomic_store_n(&media_done, ++done, __ATOMIC_RELEASE);
	}
	wanted = __atomic_load_n(&media_wanted, __ATOMIC_ACQUIRE);
	if (wanted != media_filled) {
		update_media();
		__atomic_store_n(&media_filled, wanted, __ATOMIC_RELEASE);
	}
}

static void handle_power_request(void)
{
	if (request_profile) {
		const char *error;
		request_profile = FALSE;
		Log_print("Web UI: switching to profile %s", profile_id);
		error = BMA_ProfileSwitch(profile_id);
		if (error == NULL)
			request_power = 0;
		else
			Log_print("Web UI: %s", error);
	}
	if (request_power >= 0) {
		int power_off = request_power;
		request_power = -1;
		Log_print(power_off ? "Shutting down" : "Rebooting");
		/* Shuts atari800 down, which closes the disk images. */
		Atari800_Exit(FALSE);
		BMA_SyncFiles();
		if (power_off)
			host_power_off();
		else
			host_reboot();
	}
}

void BMA_HandleRequests(void)
{
	handle_media();
	if (request_autostart) {
		request_autostart = FALSE;
		Log_print("Web UI: starting %s", autostart_path);
		if (AFILE_OpenFile(autostart_path, TRUE, 1, FALSE) == AFILE_ERROR)
			Log_print("Cannot start %s", autostart_path);
		else if (autostart_save && !CFG_WriteConfig())
			Log_print("Web UI: cannot save atari800.cfg");
	}
	if (request_coldstart) {
		request_coldstart = FALSE;
		Log_print("Web UI: cold start");
		Atari800_Coldstart();
	}
	handle_power_request();
}

/* The main loop doesn't run while a menu is open. Reboot, power off and
   media requests happen at once; for anything else this returns TRUE, and
   the menus are closed (see PLATFORM_Keyboard) so the main loop can do it. */
int BMA_MenuRequests(void)
{
	handle_media();
	handle_power_request();
	return request_coldstart || request_autostart ||
	       __atomic_load_n(&web_capture_state, __ATOMIC_ACQUIRE) == CAPTURE_QUEUED;
}
