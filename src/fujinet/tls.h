//
// tls.h - the streaming TLS client for FujiNet.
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
// Sources: Circle CSocket, Mbed TLS 2.28.
//

#ifndef BMA800XL_FUJINET_TLS_H
#define BMA800XL_FUJINET_TLS_H

class CSocket;

namespace FujiNet {

// Shared by the cleartext and TLS paths: zero means retry, never EOF.
enum { StreamEnd = -1, StreamError = -2 };

int SocketWrite(CSocket &socket, const unsigned char *data, unsigned size);

class Tls {
public:
  explicit Tls(CSocket &socket);
  ~Tls();
  bool Setup(const char *hostname);
  int Handshake();  // 1 complete, 0 retry, negative on failure
  int Read(unsigned char *data, unsigned size);
  int Write(const unsigned char *data, unsigned size);

private:
  struct Context;
  Context *ctx;
};
}  // namespace FujiNet
#endif
