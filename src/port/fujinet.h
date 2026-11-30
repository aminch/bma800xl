/*
 * fujinet.h - BMA800XL's high-level SIO network device.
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
 * Interface to atari800's SIO_Handler and Emulator Settings.
 */
#ifndef BMA800XL_FUJINET_H_
#define BMA800XL_FUJINET_H_

extern int FujiNet_enabled;
void FujiNet_Reset(void);
/* SIO completion byte, or -1 to revisit SIOV on the next emulation step. */
int FujiNet_Command(int cmd, unsigned direction, unsigned data, unsigned length, unsigned aux,
                    unsigned timeout);

#endif
