/*
 * fujinet.c - FujiNet N1: at the Atari OS SIO vector.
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
 * Sources: FujiNet firmware's lib/device/sio/sioNetwork.cpp (SIO commands
 * and fixed-length data frames) and lib/network-protocol/status_error_codes.h
 */

#include "atari.h"
#include "memory.h"
#include "fujinet.h"
#include "../host.h"

enum {
	OK = 1,
	WRITE_ONLY = 131,
	BAD_COMMAND = 132,
	READ_ONLY = 135,
	END_OF_FILE = 136,
	BAD_SPEC = 165,
	REFUSED = 200,
	TIMED_OUT = 202,
	RESET_BY_PEER = 204,
	NOT_CONNECTED = 207
};

int FujiNet_enabled;
static int active, mode, pending, last_frame;
static unsigned written;
static double deadline;
static int detail = NOT_CONNECTED;

void FujiNet_Reset(void)
{
	if (active)
		host_fujinet_close();
	active = mode = pending = 0;
	detail = NOT_CONNECTED;
}

static int fail(int code)
{
	pending = 0;
	detail = code;
	return 'E';
}

static int start_open(unsigned data, unsigned length, unsigned aux)
{
	char spec[257];
	unsigned n;
	char *url;
	FujiNet_Reset();
	if (!length || length > 256 || (aux != 4 && aux != 8 && aux != 12))
		return fail(BAD_SPEC);
	MEMORY_CopyFromMem((UWORD)data, (UBYTE *)spec, length);
	for (n = 0; n < length && spec[n] && (UBYTE)spec[n] != 0x9b; n++)
		if ((UBYTE)spec[n] < 0x20 || (UBYTE)spec[n] >= 0x7f)
			return fail(BAD_SPEC);
	spec[n] = '\0';
	if (spec[0] != 'n' && spec[0] != 'N')
		return fail(BAD_SPEC);
	url = spec + 1;
	if (*url == '1')
		url++;
	if (*url != ':' || !url[1])
		return fail(BAD_SPEC);
	if (!host_fujinet_open(url + 1))
		return fail(REFUSED);
	active = 1;
	mode = aux;
	return 'C';
}

static int network_status(unsigned *avail)
{
	*avail = 0;
	return active ? host_fujinet_status(avail) : HOST_FUJINET_CLOSED;
}

static int status_code(int state)
{
	switch (state) {
	case HOST_FUJINET_EOF:
		return END_OF_FILE;
	case HOST_FUJINET_ERROR:
		return RESET_BY_PEER;
	case HOST_FUJINET_CLOSED:
		return NOT_CONNECTED;
	default:
		return OK;
	}
}

int FujiNet_Command(int cmd, unsigned direction, unsigned data, unsigned length, unsigned aux,
                    unsigned timeout)
{
	unsigned avail, pos, n;
	int state;
	UBYTE buf[256];
	direction &= 0xc0;

	if (cmd == 'C') {
		if (direction)
			return fail(BAD_COMMAND);
		FujiNet_Reset(); /* DBYT and DAUX are unused for CLOSE. */
		return 'C';
	}
	if (cmd == 'S') {
		if (direction != 0x40 || length != 4)
			return fail(BAD_COMMAND);
		state = network_status(&avail);
		if (avail > 65535)
			avail = 65535;
		buf[0] = (UBYTE)avail;
		buf[1] = (UBYTE)(avail >> 8);
		buf[2] = state == HOST_FUJINET_CONNECTED;
		buf[3] = detail != OK ? detail : avail ? OK : status_code(state);
		MEMORY_CopyToMem(buf, (UWORD)data, 4);
		return 'C';
	}
	if (pending && pending != cmd)
		FujiNet_Reset();
	if (!pending) {
		switch (cmd) {
		case 'O':
			if (direction != 0x80)
				return fail(BAD_COMMAND);
			if (start_open(data, length, aux) != 'C')
				return 'E';
			break;
		case 'R':
		case 'W':
			if (direction != (cmd == 'R' ? 0x40u : 0x80u) || length != aux ||
			    !length)
				return fail(BAD_COMMAND);
			if (!active)
				return fail(NOT_CONNECTED);
			if (cmd == 'R' && !(mode & 4))
				return fail(WRITE_ONLY);
			if (cmd == 'W' && !(mode & 8))
				return fail(READ_ONLY);
			break;
		default:
			detail = BAD_COMMAND;
			return 'N';
		}
		written = 0;
		deadline = host_time() + (timeout ? timeout : 1) * (64.0 / 60.0);
	} else if (last_frame == Atari800_nframes)
		return -1;

	state = network_status(&avail);
	if (cmd == 'O') {
		if (state != HOST_FUJINET_CONNECTING) {
			/* A short HTTP response may already have reached EOF. */
			if (state != HOST_FUJINET_CONNECTED && state != HOST_FUJINET_EOF &&
			    !avail) {
				FujiNet_Reset();
				return fail(REFUSED);
			}
			goto complete;
		}
	} else if (cmd == 'R' && avail) {
		/* SIO reads carry no short count. Pad the end of a short frame. */
		for (pos = 0; pos < length; pos += n) {
			unsigned got = 0;
			n = length - pos < sizeof(buf) ? length - pos : sizeof(buf);
			if (avail) {
				got = host_fujinet_read(buf, avail < n ? avail : n);
				avail -= got;
			}
			while (got < n)
				buf[got++] = 0;
			MEMORY_CopyToMem(buf, (UWORD)(data + pos), n);
		}
		goto complete;
	} else if (state != HOST_FUJINET_CONNECTED)
		return fail(status_code(state));
	else if (cmd == 'W') {
		while (written < length) {
			unsigned got;
			n = length - written < sizeof(buf) ? length - written : sizeof(buf);
			MEMORY_CopyFromMem((UWORD)(data + written), buf, n);
			got = host_fujinet_write(buf, n);
			written += got;
			if (got < n)
				break;
		}
		if (written == length)
			goto complete;
	}
	if (host_time() >= deadline) {
		if (cmd == 'O')
			FujiNet_Reset();
		return fail(TIMED_OUT);
	}
	pending = cmd;
	last_frame = Atari800_nframes;
	return -1;

complete:
	pending = 0;
	detail = OK;
	return 'C';
}
