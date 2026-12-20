/*
 * profile_summary.h - what a profile sets up, from its saved files.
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
 */

#ifndef BMA800XL_PROFILE_SUMMARY_H
#define BMA800XL_PROFILE_SUMMARY_H

#ifdef __cplusplus
extern "C" {
#endif

/* Each text is "" when there is nothing to say. File names are without
   their folders. */
typedef struct {
	char machine[16];   /* "800XL", "130XE", "400/800", "5200", ... */
	int ram_kb;         /* 0 when not known */
	char tv[8];         /* "PAL" or "NTSC" */
	char resolution[16]; /* the "resolution" setting: "1280x720", "1920x1080",
	                        "composite"; "" or "auto" when not chosen */
	char os[24];        /* "Automatic", "Altirra", "rev. 2", ... */
	char basic[24];     /* "Off", "On", "Altirra", "rev. C", ...; "" on the 5200 */
	char cartridge[64];
	char hard_disk[16]; /* "ICD MIO", "CSS Black Box" */
	char hard_disk_image[64];
	char disk_set[64];
	char disks[8][64];  /* the disk set's images for D1: to D8:, "" for none */
	char autostart[64];
	char ports[64];     /* "2 Paddles, GPIO joysticks" when not all joysticks */
	char keyboard[16];  /* "US", "UK", "German", "Norwegian" */
	char picture[24];   /* "Sharp", "Smooth", "CRT", "CRT, curved" */
} ProfileSummary;

/* Fills SUMMARY for the profile ID (PROFILES_MAIN_ID for Main) from its
   bma800xl.cfg and atari800.cfg, and cmdline.txt for settings its
   bma800xl.cfg doesn't have. */
void BMA_ProfileSummary(const char *id, ProfileSummary *summary);

#ifdef __cplusplus
}
#endif

#endif
