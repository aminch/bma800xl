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
#include <string.h>

#include "config.h"
#include "cfg.h"
#include "log.h"
#include "util.h"
#include "../host.h"
#include "../options_keys.h"
#include "../profiles/profiles.h"
#include "bma800xl.h"
#include "menu.h"
#include "profile_summary.h"
#include "profiles_atari.h"

/* A profile's file, as atari800 opens it. */
static void atari_path(const char *id, const char *file, char *path)
{
	char card_path[PROFILES_MAX_PATH_LEN];
	profiles_path(id, file, card_path, sizeof card_path);
	/* card_path starts with '/'. */
	Util_catpath(path, BMA_SdRoot(), card_path + 1);
}

const char *BMA_ProfileAtariConfig(void)
{
	static char path[FILENAME_MAX];

	if (profiles_running_is_main())
		return NULL;
	atari_path(profiles_running()->id, DEFAULT_CFG_NAME, path);
	return path;
}

const char *BMA_ProfileSwitch(const char *id)
{
	ProfileSummary summary;
	BMA_MenuSaveRunningMode();
	if (profiles_switch_to(id) != PROFILES_OK)
		return "Cannot switch profile";
	BMA_ProfileSummary(id, &summary);
	if (!BMA_MenuVideoMode(strcmp(summary.tv, "NTSC") == 0, summary.resolution))
		Log_print("Cannot write video.txt");
	return NULL;
}

const char *BMA_ProfileCreate(const char *name)
{
	char id[PROFILES_MAX_ID_LEN + 1];
	char card_path[PROFILES_MAX_PATH_LEN];
	char path[FILENAME_MAX];
	const char *error;

	BMA_MenuSaveRunningMode();
	if (profiles_create(name, id, sizeof id) != PROFILES_OK)
		return "Cannot create the profile";
	profiles_path(id, OPTIONS_SETTINGS_FILE, card_path, sizeof card_path);
	atari_path(id, DEFAULT_CFG_NAME, path);
	if (!host_options_save_profile_to(card_path) || !CFG_WriteConfigTo(path))
		error = "Cannot save the profile's settings";
	else
		error = BMA_ProfileSwitch(id);
	if (error != NULL)
		profiles_delete(id);
	return error;
}
