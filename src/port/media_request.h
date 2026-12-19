/*
 * media_request.h - the web UI's view of the Atari's media, and its
 * requests to insert and eject them.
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
 * Done in webui_requests.c. The queue of media requests follows BMC64's
 * emu_media_interrupt() (third_party/common/ui.c).
 */

#ifndef BMA800XL_MEDIA_REQUEST_H
#define BMA800XL_MEDIA_REQUEST_H

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BMA_MEDIA_DRIVES 8
#define BMA_MEDIA_PATH_MAX FILENAME_MAX
/* Requests that can wait at once. */
#define BMA_MEDIA_QUEUE 4

enum bma_drive_state { BMA_DRIVE_OFF, BMA_DRIVE_EMPTY, BMA_DRIVE_INSERTED };
/* The hard disk interface: none, the ICD MIO or the CSS Black Box. */
enum bma_hard_disk { BMA_HDD_OFF, BMA_HDD_MIO, BMA_HDD_BB };

/* What is in the Atari. Paths are as atari800 has them; "" when nothing is
   in. Large: keep it out of a task's stack. */
struct bma_media {
	int drive_state[BMA_MEDIA_DRIVES];     /* D1: to D8: */
	char drive[BMA_MEDIA_DRIVES][BMA_MEDIA_PATH_MAX];
	int cart_type;                         /* atari800's type, 0 for none */
	char cart_description[64];
	char cart[BMA_MEDIA_PATH_MAX];
	char cassette[BMA_MEDIA_PATH_MAX];
	/* The hard disk interface set ("pbi" in bma800xl.cfg) and the one
	   running since boot, BMA_HDD_*; the set interface's disk image and
	   ROM ("" when off); TRUE if a change waits for a reboot. */
	int hdd_interface;
	int hdd_running;
	char hdd_disk[BMA_MEDIA_PATH_MAX];
	char hdd_rom[BMA_MEDIA_PATH_MAX];
	int hdd_reboot;
};

/* Asks the emulator to bring the record of what is in the Atari up to
   date, at the end of its current frame or at once while a menu is open.
   Returns a ticket for bma_media_get(). Several callers may ask at once. */
unsigned bma_request_media(void);

/* Copies the record. Returns TRUE if it was brought up to date after TICKET
   was asked for, FALSE if that hasn't happened yet: the caller waits and
   tries again, or after a timeout uses the older copy. */
int bma_media_get(unsigned ticket, struct bma_media *media);

/* Each queues a request and returns FALSE if BMA_MEDIA_QUEUE are already
   waiting. They are done in the order sent, also while a menu is open,
   without closing it. DRIVE is 1 to 8. Whether a file could be used is only
   seen in bma_media_get() afterwards, and in the log. */
int bma_request_disk_insert(int drive, const char *path);
int bma_request_disk_eject(int drive);
/* Switches the drive off, ejecting any disk, as atari800's Disk menu does.
   Inserting a disk switches it on again. */
int bma_request_disk_off(int drive);
/* Removes the cartridge, as atari800's Cartridge menu does: that restarts
   the Atari unless CARTRIDGE_AUTOREBOOT is off in atari800.cfg. SAVE then
   writes atari800.cfg, so it stays out after a reboot. */
int bma_request_cart_eject(int save);
int bma_request_tape_insert(const char *path);
int bma_request_tape_eject(void);
/* Sets the hard disk interface (BMA_HDD_*) and, unless PATH is NULL or "",
   its disk image, as the BMA800XL menu's Hard Disk page does: saved in
   bma800xl.cfg and atari800.cfg, used after a reboot. */
int bma_request_hard_disk(int interface, const char *path);

#ifdef __cplusplus
}
#endif

#endif
