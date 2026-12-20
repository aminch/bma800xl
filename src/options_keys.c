//
// options_keys.c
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

#include "options_keys.h"

#include <string.h>

// The settings kept in bma800xl-global.cfg (the options table in
// docs/USER_GUIDE.md).
static const char *const global_keys[] = {
    "network", "webui", "webui_pin", "timezone",
    "enable_logging", "serial_monitor",
    "video_driver", "crt_gpu", "crt_gpu_test", "resolution",
    "audio_out", "audio_buffer_ms",
};

int options_key_is_global(const char *name) {
  for (unsigned i = 0; i < sizeof(global_keys) / sizeof(global_keys[0]); i++) {
    if (strcmp(name, global_keys[i]) == 0) {
      return 1;
    }
  }
  return 0;
}
