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

#endif
