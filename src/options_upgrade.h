//
// options_upgrade.h
//
// BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
// Copyright (C) 2026 aminch <https://github.com/aminch>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
//
// Brings the settings files in the root of the SD card (options_keys.h) up
// to the current config_version, once, at boot, before they are read.
//
// Version 0 to 1: bma800xl.cfg without config_version holds every setting.
// Its global settings move to bma800xl-global.cfg (where that file already
// has one, its value is kept), and both files get config_version=1.
//
// Each file is replaced by writing <name>.new, removing the old file and
// renaming; a power cut part way is finished, or undone, at the next boot.
// File access is sd_fs.h, so tools/hostsim tests it on the PC.
//

#ifndef BMA800XL_OPTIONS_UPGRADE_H_
#define BMA800XL_OPTIONS_UPGRADE_H_

#ifdef __cplusplus
extern "C" {
#endif

// Returns 0 if there was nothing to do, 1 if the files were upgraded and -1
// on an error. LOG gets one line about what was done or went wrong, or "",
// for the caller to log once logging has started.
int options_upgrade(char *log, int log_size);

#ifdef __cplusplus
}
#endif

#endif
