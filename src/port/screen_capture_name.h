/*
 * screen_capture_name.h - labels derived from Atari media filenames.
 * Source: BMA800XL's screen capture filename convention.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BMA800XL_SCREEN_CAPTURE_NAME_H
#define BMA800XL_SCREEN_CAPTURE_NAME_H

#define BMA_CAPTURE_LABEL_MAX 64
#define BMA_CAPTURE_NUMBER_WIDTH 6
#define BMA_CAPTURE_NUMBER_MAX 999999U

void BMA_ScreenCaptureLabel(const char *path, char label[BMA_CAPTURE_LABEL_MAX]);
/* Returns zero for names outside the numbered PNG convention. */
unsigned BMA_ScreenCaptureNumber(const char *name);

#endif
