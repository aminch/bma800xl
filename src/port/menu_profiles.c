/*
 * menu_profiles.c - the BMA800XL menu's Profiles screens.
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
 *
 * Selecting, making, renaming and deleting profiles (src/profiles/), with
 * atari800's ui.h interface as the rest of the menu.
 */

#include "config.h"

#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "util.h"

#include "../profiles/profiles.h"
#include "menu.h"
#include "profile_summary.h"
#include "profiles_atari.h"

#define MAX_LISTED 64
/* The menu's width for a summary line. */
#define LINE_WIDTH 36

static ProfileInfo listed[MAX_LISTED];
static int n_listed;

/* Main and every profile, or with OTHERS_ONLY those that can be deleted:
   not Main and not the running one. */
static void read_list(int others_only)
{
	int n = profiles_list_open();
	int i;
	n_listed = 0;
	for (i = 0; i < n && n_listed < MAX_LISTED; i++) {
		const ProfileInfo *info = profiles_list_at(i);
		if (others_only && (strcmp(info->id, PROFILES_MAIN_ID) == 0
		                    || strcmp(info->id, profiles_running()->id) == 0))
			continue;
		listed[n_listed++] = *info;
	}
	profiles_list_close();
}

/* Chooses from the list read; returns its index, or -1. */
static int choose_listed(const char *title, int current)
{
	static UI_tMenuItem items[MAX_LISTED + 1];
	int i;
	for (i = 0; i < n_listed; i++) {
		items[i].flags = UI_ITEM_ACTION;
		items[i].retval = i;
		items[i].prefix = NULL;
		items[i].item = listed[i].name;
		items[i].suffix = strcmp(listed[i].id, profiles_running()->id) == 0 ? "(*)" : NULL;
	}
	items[n_listed].flags = UI_ITEM_END;
	return UI_driver->fSelect(title, 0, current, items, NULL);
}

static int confirm(const char *title, const char *question, const char *action)
{
	enum { Q_YES, Q_NO };
	static UI_tMenuItem items[] = {
		UI_MENU_LABEL(NULL),
		UI_MENU_LABEL(""),
		UI_MENU_ACTION(Q_YES, NULL),
		UI_MENU_ACTION(Q_NO, "Cancel"),
		UI_MENU_END
	};
	items[0].item = (char *) question;
	items[2].item = (char *) action;
	return UI_driver->fSelect(title, 0, Q_YES, items, NULL) == Q_YES;
}

/* Adds "LABEL: VALUE", cut to the menu's width, when VALUE says something. */
static void add_line(char lines[][LINE_WIDTH + 1], int *n, const char *label, const char *value)
{
	char line[160];
	if (value[0] == '\0')
		return;
	snprintf(line, sizeof(line), "%s: %s", label, value);
	Util_strlcpy(lines[(*n)++], line, LINE_WIDTH + 1);
}

/* A profile's page: its summary (with the disk set's disks), then ACTION (none when NULL) and Back,
   which is selected. Returns TRUE if ACTION was chosen. */
static int profile_page(const ProfileInfo *info, const char *action)
{
	enum { P_ACTION, P_BACK };
	static char lines[13 + 8][LINE_WIDTH + 1];
	static UI_tMenuItem items[13 + 8 + 4];
	char text[96];
	ProfileSummary s;
	int n = 0, i;

	BMA_ProfileSummary(info->id, &s);
	if (s.ram_kb > 0)
		snprintf(text, sizeof(text), "%s %dK", s.machine, s.ram_kb);
	else
		snprintf(text, sizeof(text), "%s", s.machine);
	add_line(lines, &n, "Machine", text);
	BMA_MenuVideoModeText(strcmp(s.tv, "NTSC") == 0, s.resolution, text, sizeof(text));
	add_line(lines, &n, "Video mode", text);
	add_line(lines, &n, "OS", s.os);
	add_line(lines, &n, "BASIC", s.basic);
	add_line(lines, &n, "Cartridge", s.cartridge);
	if (s.hard_disk[0] != '\0') {
		snprintf(text, sizeof(text), "%s%s%s", s.hard_disk,
		         s.hard_disk_image[0] != '\0' ? ", " : "", s.hard_disk_image);
		add_line(lines, &n, "Hard disk", text);
	}
	add_line(lines, &n, "Disk set", s.disk_set);
	if (s.disk_set[0] != '\0') {
		for (i = 0; i < 8; i++) {
			char label[8];
			snprintf(label, sizeof(label), "  D%d", i + 1);
			add_line(lines, &n, label, s.disks[i]);
		}
	}
	add_line(lines, &n, "Autostart", s.autostart);
	add_line(lines, &n, "Ports", s.ports);
	add_line(lines, &n, "Keyboard", s.keyboard);
	add_line(lines, &n, "Picture", s.picture);

	for (i = 0; i < n; i++) {
		UI_tMenuItem label = UI_MENU_LABEL(lines[i]);
		items[i] = label;
	}
	{
		UI_tMenuItem blank = UI_MENU_LABEL("");
		UI_tMenuItem act = UI_MENU_ACTION(P_ACTION, (char *) action);
		UI_tMenuItem back = UI_MENU_ACTION(P_BACK, "Back");
		items[n++] = blank;
		if (action != NULL)
			items[n++] = act;
		items[n++] = back;
	}
	items[n].flags = UI_ITEM_END;
	return UI_driver->fSelect(info->name, 0, P_BACK, items, NULL) == P_ACTION;
}

/* Returns TRUE to reboot into the profile chosen. */
static int select_profile(void)
{
	int current = 0;
	read_list(FALSE);
	for (;;) {
		const ProfileInfo *info;
		const char *error;
		int running;

		current = choose_listed("Select Profile", current);
		if (current < 0)
			return FALSE;
		info = &listed[current];
		running = strcmp(info->id, profiles_running()->id) == 0;
		if (!profile_page(info, running ? NULL : "Switch and Reboot"))
			continue;
		error = BMA_ProfileSwitch(info->id);
		if (error == NULL)
			return TRUE;
		UI_driver->fMessage(error, 1);
	}
}

/* Returns TRUE to reboot into the new profile. */
static int new_profile(void)
{
	char name[PROFILES_MAX_NAME_LEN + 1] = "";
	const char *error;
	if (!UI_driver->fEditString("New Profile Name", name, sizeof(name)) || name[0] == '\0')
		return FALSE;
	error = BMA_ProfileCreate(name);
	if (error == NULL)
		return TRUE;
	UI_driver->fMessage(error, 1);
	return FALSE;
}

static void rename_profile(void)
{
	char name[PROFILES_MAX_NAME_LEN + 1];
	Util_strlcpy(name, profiles_running()->name, sizeof(name));
	if (UI_driver->fEditString("Profile Name", name, sizeof(name))
	    && profiles_rename(profiles_running()->id, name) != PROFILES_OK)
		UI_driver->fMessage("Cannot rename the profile", 1);
}

static void delete_profile(void)
{
	int current = 0;
	read_list(TRUE);
	while (n_listed > 0) {
		char question[80];
		current = choose_listed("Delete Profile", current < n_listed ? current : 0);
		if (current < 0)
			return;
		if (!profile_page(&listed[current], "Delete This Profile"))
			continue;
		snprintf(question, sizeof(question), "Delete %s?", listed[current].name);
		if (!confirm("Delete Profile", question, "Delete"))
			continue;
		if (profiles_delete(listed[current].id) != PROFILES_OK)
			UI_driver->fMessage("Cannot delete the profile", 1);
		read_list(TRUE);
	}
}

int BMA_MenuProfiles(void)
{
	enum { P_SELECT, P_NEW, P_RENAME, P_DELETE };
	static UI_tMenuItem items[] = {
		UI_MENU_SUBMENU(P_SELECT, "Select Profile"),
		UI_MENU_ACTION(P_NEW, "New Profile from Current Settings"),
		UI_MENU_ACTION(P_RENAME, "Rename Profile"),
		UI_MENU_SUBMENU(P_DELETE, "Delete Profile"),
		UI_MENU_END
	};
	int option = P_SELECT;

	for (;;) {
		/* Main keeps its name; only profiles other than Main and the running
		   one can be deleted. */
		items[P_RENAME].flags = profiles_running_is_main() ? UI_ITEM_HIDDEN : UI_ITEM_ACTION;
		read_list(TRUE);
		items[P_DELETE].flags = n_listed > 0 ? UI_ITEM_SUBMENU : UI_ITEM_HIDDEN;

		option = UI_driver->fSelect("Profiles", 0, option, items, NULL);
		switch (option) {
		case P_SELECT:
			if (select_profile())
				return TRUE;
			break;
		case P_NEW:
			if (new_profile())
				return TRUE;
			break;
		case P_RENAME:
			rename_profile();
			break;
		case P_DELETE:
			delete_profile();
			break;
		default:
			return FALSE;
		}
	}
}
