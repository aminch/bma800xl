/*
 * file_selector.c - USB sticks and the drives in atari800's file selector.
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
 * Moved from platform.c. The file selector's drive page and [..] entries
 * are the port's side of src/patches/atari800_ui_basic_drives.diff.
 */

#include "config.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "atari.h"
#include "cassette.h"
#include "log.h"
#include "sio.h"
#include "util.h"

#include "../host.h"
#include "bma800xl.h"

/* ---- USB sticks ------------------------------------------------------------- */

/* The sticks the media were loaded from, as host_usb_stick() numbers them. */
static unsigned usb_stick[HOST_USB_STICKS];

/* The file selector's names for the drives. */
static const char *const usb_drive_name[HOST_USB_STICKS] = {"[USB:]", "[USB2:]", "[USB3:]"};

static int on_usb_stick(int n, const char *path)
{
	const char *root = host_usb_root(n);
	return strncasecmp(path, root, strlen(root)) == 0;
}

void BMA_ReadUsbSticks(void)
{
	int n;
	for (n = 0; n < HOST_USB_STICKS; n++)
		usb_stick[n] = host_usb_stick(n);
}

/* Disk and cassette images are read from their files while they are in;
   when the stick they are on is pulled out or swapped, they are ejected.
   Cartridges are loaded into memory and stay. */
void BMA_CheckUsbSticks(void)
{
	int n, i;

	for (n = 0; n < HOST_USB_STICKS; n++) {
		unsigned stick = host_usb_stick(n);
		if (stick == usb_stick[n])
			continue;
		if (usb_stick[n] != 0) {
			for (i = 0; i < SIO_MAX_DRIVES; i++) {
				if ((SIO_drive_status[i] == SIO_READ_ONLY || SIO_drive_status[i] == SIO_READ_WRITE)
				    && on_usb_stick(n, SIO_filename[i])) {
					Log_print("USB stick %s removed: D%d: ejected", host_usb_root(n), i + 1);
					SIO_Dismount(i + 1);
				}
			}
			if (CASSETTE_status != CASSETTE_STATUS_NONE && on_usb_stick(n, CASSETTE_filename)) {
				Log_print("USB stick %s removed: cassette ejected", host_usb_root(n));
				CASSETTE_Remove();
			}
		}
		usb_stick[n] = stick;
	}
}

/* ---- File selector ---------------------------------------------------------- */

/* atari800's file selector (src/patches/atari800_ui_basic_drives.diff):
   folders have a "[..]" entry and, while a stick is plugged in, a
   "[Drives]" entry for a page listing the drives, which is also the page
   above a drive's root. */

/* The drive page's directory name, which no file system path can be. */
#define DRIVES_PAGE "<drives>"

/* The same directory, ignoring case and trailing slashes. */
static int same_dir(const char *a, const char *b)
{
	size_t la = strlen(a), lb = strlen(b);
	while (la > 1 && a[la - 1] == '/')
		la--;
	while (lb > 1 && b[lb - 1] == '/')
		lb--;
	return la == lb && strncasecmp(a, b, la) == 0;
}

/* The drive page's entry for DIR when it is a drive's root, or NULL. */
static const char *root_drive(const char *dir)
{
	char cwd[FILENAME_MAX];
	int n;

	if (same_dir(dir, BMA_SdRoot()) || same_dir(dir, "/") || same_dir(dir, "SD:/")
	    || (getcwd(cwd, sizeof(cwd)) != NULL && same_dir(dir, cwd)))
		return "[SD:]";
	for (n = 0; n < HOST_USB_STICKS; n++)
		if (same_dir(dir, host_usb_root(n)))
			return usb_drive_name[n];
	return NULL;
}

static int any_usb_stick(void)
{
	int n;
	for (n = 0; n < HOST_USB_STICKS; n++)
		if (host_usb_stick(n) != 0)
			return TRUE;
	return FALSE;
}

const char *BMA_FileDrivesPage(void)
{
	return DRIVES_PAGE;
}

int BMA_FileIsDrives(const char *dir)
{
	return strcmp(dir, DRIVES_PAGE) == 0;
}

/* [SD:], then the sticks plugged in. */
const char *BMA_FileDrive(int i)
{
	int n;

	if (i == 0)
		return "[SD:]";
	for (n = 0; n < HOST_USB_STICKS; n++)
		if (host_usb_stick(n) != 0 && --i == 0)
			return usb_drive_name[n];
	return NULL;
}

const char *BMA_FileDriveDir(const char *name)
{
	int n;

	if (strcmp(name, "[SD:]") == 0)
		return BMA_SdRoot();
	for (n = 0; n < HOST_USB_STICKS; n++)
		if (strcmp(name, usb_drive_name[n]) == 0)
			return host_usb_root(n);
	return NULL;
}

/* The folder above DIR in PARENT, and DIR's name in it in NAME (both
   FILENAME_MAX). A drive's root has the drive page above it while a stick
   is plugged in. Returns FALSE if there is nothing above. */
int BMA_FileParent(const char *dir, char *parent, char *name)
{
	const char *drive;
	size_t len;

	if (BMA_FileIsDrives(dir))
		return FALSE;
	drive = root_drive(dir);
	if (drive != NULL) {
		if (!any_usb_stick())
			return FALSE;
		/* "[USB:]" without its brackets */
		len = strlen(drive) - 2;
		memcpy(name, drive + 1, len);
		name[len] = '\0';
		strcpy(parent, DRIVES_PAGE);
		return TRUE;
	}
	Util_splitpath(dir, parent, name);
	return parent[0] != '\0';
}

/* The title: the folder with its drive ("SD:/games"), or "Drives". */
const char *BMA_FileTitle(const char *dir)
{
	static char title[FILENAME_MAX];

	if (BMA_FileIsDrives(dir))
		return "Drives";
	if (root_drive(dir) != NULL && strcmp(root_drive(dir), "[SD:]") == 0)
		return "SD:/";
	if (dir[0] == '/' && strcmp(BMA_SdRoot(), "/") == 0) {
		snprintf(title, sizeof(title), "SD:%s", dir);
		return title;
	}
	return dir;
}
