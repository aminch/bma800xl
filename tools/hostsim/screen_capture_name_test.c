/*
 * screen_capture_name_test.c - unit tests for screen capture filename labels.
 * Source: BMA800XL's screen capture filename convention.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdio.h>
#include <string.h>

#include "screen_capture_name.h"

int main(void)
{
	static const struct {
		const char *path;
		const char *expected;
	} cases[] = {
		{"USB:/Atari Stash/Ballblazer (1985) [!].car", "ballblazer-1985"},
		{"SD:SUPER   GAME__2.XEX", "super-game-2"},
		{"C:\\games\\super.game-2.atr", "super-game-2"},
		{"/disk/Games/  ~~Demo!!  ", "demo"},
		{"../some/path/___.atr", "atari"},
		{"SD:/empty/", "atari"},
		{NULL, "atari"},
		{"\xc3\x85" "Zone.atr", "zone"},
	};
	static const struct {
		const char *name;
		unsigned expected;
	} numbers[] = {
		{"000042-ballblazer.png", 42},
		{"999999-atari.PNG", 999999},
		{"atari-000001.png", 0},
		{"00001-atari.png", 0},
		{"1000000-atari.png", 0},
		{"000001-.png", 0},
		{"000001-atari.png.tmp", 0},
		{"000001", 0},
	};
	char label[BMA_CAPTURE_LABEL_MAX];
	char long_name[BMA_CAPTURE_LABEL_MAX + 8];
	char expected[BMA_CAPTURE_LABEL_MAX];
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
		BMA_ScreenCaptureLabel(cases[i].path, label);
		if (strcmp(label, cases[i].expected) != 0) {
			fprintf(stderr, "case %zu: expected '%s', got '%s'\n",
			        i, cases[i].expected, label);
			return 1;
		}
	}

	memset(long_name, 'A', BMA_CAPTURE_LABEL_MAX - 2);
	strcpy(long_name + BMA_CAPTURE_LABEL_MAX - 2, " _b.xex");
	memset(expected, 'a', BMA_CAPTURE_LABEL_MAX - 2);
	expected[BMA_CAPTURE_LABEL_MAX - 2] = '\0';
	BMA_ScreenCaptureLabel(long_name, label);
	if (strcmp(label, expected) != 0) {
		fprintf(stderr, "expected a bounded label without a trailing separator, got '%s'\n", label);
		return 1;
	}
	for (i = 0; i < sizeof(numbers) / sizeof(numbers[0]); ++i) {
		unsigned number = BMA_ScreenCaptureNumber(numbers[i].name);
		if (number != numbers[i].expected) {
			fprintf(stderr, "%s: expected %u, got %u\n",
			        numbers[i].name, numbers[i].expected, number);
			return 1;
		}
	}
	puts("PASS screen capture labels and sequence numbers");
	return 0;
}
