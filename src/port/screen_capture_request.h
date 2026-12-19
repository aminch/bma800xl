/*
 * screen_capture_request.h - WebUI requests for the emulator's frame loop.
 * Source: BMA800XL's emulator request handling in webui_requests.c.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BMA800XL_SCREEN_CAPTURE_REQUEST_H
#define BMA800XL_SCREEN_CAPTURE_REQUEST_H

#include "screen_capture_name.h"

#define BMA_CAPTURE_FILENAME_MAX (BMA_CAPTURE_NUMBER_WIDTH + 1 + BMA_CAPTURE_LABEL_MAX + 4)

#ifdef __cplusplus
extern "C" {
#endif

enum bma_capture_result {
	BMA_CAPTURE_PENDING, BMA_CAPTURE_SAVED, BMA_CAPTURE_FAILED, BMA_CAPTURE_TIMED_OUT
};

/* Only the caller that successfully queues a request may collect its result. */
int bma_request_screen_capture(void);
enum bma_capture_result bma_screen_capture_result(char name[BMA_CAPTURE_FILENAME_MAX], int timeout);

#ifdef __cplusplus
}
#endif

#endif
