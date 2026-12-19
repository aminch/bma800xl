/*
 * screen_capture.c - saves the Atari's screen as a PNG file.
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
 * Moved from platform.c. Screen indices and palette: atari800's screen.h
 * and colours.h. Indexed PNG output: libpng's simplified write API (png.h).
 * File names: screen_capture_name.c.
 */

#include "config.h"

#include <dirent.h>
#include <errno.h>
#include <png.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "atari.h"
#include "cartridge.h"
#include "colours.h"
#include "log.h"
#include "screen.h"
#include "sio.h"

#include "bma800xl.h"
#include "screen_capture_name.h"
#include "screen_capture_request.h"

static const char *screen_capture_source(void)
{
	if (CARTRIDGE_main.type > CARTRIDGE_NONE)
		return CARTRIDGE_main.filename;
	if (SIO_drive_status[0] == SIO_READ_ONLY || SIO_drive_status[0] == SIO_READ_WRITE)
		return SIO_filename[0];
	return NULL;
}

static unsigned next_screen_capture_number(const char *path)
{
	DIR *dir = opendir(path);
	struct dirent *entry;
	unsigned highest = 0;
	int read_error, close_error;

	if (dir == NULL) {
		Log_print("Cannot open screen capture folder %s: %s", path, strerror(errno));
		return 0;
	}
	for (;;) {
		errno = 0;
		entry = readdir(dir);
		if (entry == NULL)
			break;
		unsigned number = BMA_ScreenCaptureNumber(entry->d_name);
		if (number > highest)
			highest = number;
	}
	read_error = errno;
	close_error = closedir(dir);
	if (read_error != 0)
		Log_print("Cannot read screen capture folder %s: %s", path, strerror(read_error));
	else if (close_error != 0)
		Log_print("Cannot close screen capture folder %s: %s", path, strerror(errno));
	return read_error == 0 && close_error == 0 ? highest + 1 : 0;
}

/* Screen indices and palette: atari800's screen.h and colours.h.
   Indexed PNG output: libpng's simplified write API (png.h). */
int BMA_SaveScreenCapture(char name[BMA_CAPTURE_FILENAME_MAX])
{
	static unsigned next_number;
	const char *root = BMA_SdRoot();
	char label[BMA_CAPTURE_LABEL_MAX];
	char dir[FILENAME_MAX], path[FILENAME_MAX];
	png_image image = {0};
	png_byte palette[256 * 3];
	const UBYTE *pixels;
	FILE *file;
	int i, n, written, closed;

	BMA_ScreenCaptureLabel(screen_capture_source(), label);
	n = snprintf(dir, sizeof(dir), "%s%sscreencaptures", root,
	             *root && root[strlen(root) - 1] == '/' ? "" : "/");
	if (n < 0 || n >= (int) sizeof(dir)) {
		Log_print("Screen capture folder path is too long");
		return FALSE;
	}
	if (mkdir(dir, 0777) != 0 && errno != EEXIST) {
		Log_print("Cannot create screen capture folder %s: %s", dir, strerror(errno));
		return FALSE;
	}
	if (next_number == 0) {
		next_number = next_screen_capture_number(dir);
		if (next_number == 0)
			return FALSE;
	}
	for (;;) {
		if (next_number > BMA_CAPTURE_NUMBER_MAX) {
			Log_print("Screen capture numbering exhausted in %s", dir);
			return FALSE;
		}
		snprintf(name, BMA_CAPTURE_FILENAME_MAX, "%0*u-%s.png",
		         BMA_CAPTURE_NUMBER_WIDTH, next_number, label);
		n = snprintf(path, sizeof(path), "%s/%s", dir, name);
		if (n < 0 || n >= (int) sizeof(path)) {
			Log_print("No usable screen capture filename in %s", dir);
			return FALSE;
		}
		/* Circle's SD file adapter does not implement fdopen's F_GETFL. */
		file = fopen(path, "wbx");
		if (file != NULL)
			break;
		if (errno != EEXIST) {
			Log_print("Cannot create screen capture %s: %s", path, strerror(errno));
			return FALSE;
		}
		++next_number;
	}
	pixels = (const UBYTE *) Screen_atari +
	         Screen_visible_y1 * Screen_WIDTH + Screen_visible_x1;
	for (i = 0; i < 256; ++i) {
		palette[3 * i] = Colours_GetR(i);
		palette[3 * i + 1] = Colours_GetG(i);
		palette[3 * i + 2] = Colours_GetB(i);
	}
	image.version = PNG_IMAGE_VERSION;
	image.width = Screen_visible_x2 - Screen_visible_x1;
	image.height = Screen_visible_y2 - Screen_visible_y1;
	image.format = PNG_FORMAT_RGB_COLORMAP;
	image.colormap_entries = 256;
	image.flags = PNG_IMAGE_FLAG_FAST;
	written = png_image_write_to_stdio(&image, file, 0, pixels, Screen_WIDTH, palette);
	if (!written)
		Log_print("Cannot write screen capture %s: %s", path, image.message);
	closed = fclose(file);
	if (closed != 0)
		Log_print("Cannot close screen capture %s: %s", path, strerror(errno));
	if (written && closed == 0) {
		++next_number;
		Log_print("Screen capture saved: %s", path);
		return TRUE;
	}
	if (unlink(path) != 0)
		Log_print("Cannot remove incomplete screen capture %s: %s", path, strerror(errno));
	return FALSE;
}
