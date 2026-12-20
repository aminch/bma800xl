/*
 * profiles_atari.h - atari800's files for the running profile.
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
 * Main keeps atari800.cfg in the root of the SD card; any other profile
 * keeps its own in its folder (src/profiles/).
 */

#ifndef BMA800XL_PROFILES_ATARI_H
#define BMA800XL_PROFILES_ATARI_H

/* The running profile's atari800.cfg, or NULL for Main (atari800 then finds
   it next to argv[0]). */
const char *BMA_ProfileAtariConfig(void);

/* Gets the next boot ready to start profile ID: the running profile's video
   mode saved if it has none, active.txt, then ID's video mode in video.txt
   (only logged if that fails). The caller then reboots. Returns NULL, or what went
   wrong. */
const char *BMA_ProfileSwitch(const char *id);

/* Makes a profile called NAME with the running settings, including those
   not saved yet, and gets the next boot ready to start it. The caller then
   reboots. Returns NULL, or what went wrong. */
const char *BMA_ProfileCreate(const char *name);

#endif
