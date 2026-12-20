/*
 * profiles_atari.c - atari800's files for the running profile.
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

#include <stdio.h>

#include "config.h"
#include "util.h"
#include "bma800xl.h"
#include "profiles_atari.h"
#include "../profiles/profiles.h"

const char *BMA_ProfileAtariConfig(void)
{
	static char path[FILENAME_MAX];
	char card_path[PROFILES_MAX_PATH_LEN];

	if (profiles_running_is_main())
		return NULL;
	profiles_path(profiles_running()->id, DEFAULT_CFG_NAME, card_path,
	              sizeof card_path);
	/* card_path starts with '/'. */
	Util_catpath(path, BMA_SdRoot(), card_path + 1);
	return path;
}
