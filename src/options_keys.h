//
// options_keys.h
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
// The BMA800XL settings files. bma800xl-global.cfg holds the settings of
// the Pi itself (network, web UI, time zone, logging, display driver, sound
// output); bma800xl.cfg holds every other setting. Both are key=value lines
// with # comments, and start with config_version, the files' format (a file
// without it is version 0, from before bma800xl-global.cfg).
//

#ifndef BMA800XL_OPTIONS_KEYS_H_
#define BMA800XL_OPTIONS_KEYS_H_

#ifdef __cplusplus
extern "C" {
#endif

#define OPTIONS_GLOBAL_FILE "bma800xl-global.cfg"
#define OPTIONS_SETTINGS_FILE "bma800xl.cfg"

#define OPTIONS_VERSION_KEY "config_version"
#define OPTIONS_CONFIG_VERSION 1

// The comment lines at the top of each file, with CRLF line ends.
#define OPTIONS_GLOBAL_HEADER                                                  \
  "# BMA800XL settings shared by every profile, written by its menu (F1).\r\n" \
  "# These win over the same options in cmdline.txt.\r\n"
#define OPTIONS_SETTINGS_HEADER                                                \
  "# BMA800XL settings, written by its menu (F1).\r\n"                         \
  "# These win over the same options in cmdline.txt.\r\n"

// 1 if NAME is kept in bma800xl-global.cfg.
int options_key_is_global(const char *name);

#ifdef __cplusplus
}
#endif

#endif
