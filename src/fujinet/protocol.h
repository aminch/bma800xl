//
// protocol.h - FujiNet URL and protocol decoders.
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
// Sources: RFC 3986, RFC 9110/9112 and RFC 854.
//

#ifndef BMA800XL_FUJINET_PROTOCOL_H
#define BMA800XL_FUJINET_PROTOCOL_H

#include <stdint.h>

namespace FujiNet {

struct Url {
  enum Scheme { Tcp, Telnet, Http, Https } scheme;

  char host[254], path[1024];
  unsigned port;
  bool IsStream() const { return scheme == Tcp || scheme == Telnet; }
  bool Parse(const char *text);
  bool Redirect(const char *location);
  int Authority(char *out, unsigned size) const;
};

class Response {
public:
  enum State { Headers, Body, Redirect, Done, Failed };

  State state = Headers;
  char location[1024] = {};
  // Returns true only for a payload byte (including the last one).
  bool Feed(unsigned char byte);
  void End();

private:
  enum Phase { Status, Fields, Plain, Fixed, Size, Chunk, CR, LF, Trailers };

  Phase phase = Status;
  char line[2048];
  unsigned length = 0, metadata = 0, code = 0;
  uint64_t remaining = 0;
  bool hasLength = false, chunked = false, cr = false;
  bool Line();
};

class TelnetCodec {
public:
  // A negotiation reply, if any, occupies the first three bytes of reply.
  bool Feed(unsigned char byte, unsigned char reply[3], unsigned &count);

private:
  enum Phase { Data, Command, Option, Sub, SubCommand } phase = Data;

  unsigned char verb = 0;
  unsigned local = 0, remote = 0;
};

}  // namespace FujiNet
#endif
