//
// protocol.cpp - URI parsing and streaming HTTP and Telnet decoding.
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
// Sources: RFC 3986 section 5, RFC 9110/9112 and RFC 854.
//

#include "protocol.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace FujiNet {
namespace {
bool alpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

bool digit(char c) { return c >= '0' && c <= '9'; }

bool uriCharacters(const char *s) {
  for (; *s; ++s) {
    if ((unsigned char)*s <= 32 || (unsigned char)*s >= 127 || *s == '\\') {
      return false;
    }
  }
  return true;
}

unsigned portFor(Url::Scheme scheme) {
  switch (scheme) {
    case Url::Telnet:
      return 23;
    case Url::Http:
      return 80;
    case Url::Https:
      return 443;
    default:
      return 0;
  }
}

bool number(const char *s, unsigned base, uint64_t &out, const char **end) {
  const char *p = s;
  out = 0;
  for (;; ++p) {
    unsigned n;
    if (digit(*p)) {
      n = *p - '0';
    } else if (*p >= 'a' && *p <= 'f') {
      n = *p - 'a' + 10;
    } else if (*p >= 'A' && *p <= 'F') {
      n = *p - 'A' + 10;
    } else {
      break;
    }
    if (n >= base) {
      break;
    }
    if (out > (UINT64_MAX - n) / base) {
      return false;
    }
    out = out * base + n;
  }
  *end = p;
  return p != s;
}

// Remove literal dot segments without decoding escapes or modifying the query.
void normalise(char *path) {
  char *src = path, *dst = path;
  while (*src && *src != '?') {
    const char *part = ++src;
    src += strcspn(src, "/?");
    unsigned len = src - part;
    bool up = len == 2 && !memcmp(part, "..", 2);
    if (up || (len == 1 && part[0] == '.')) {
      if (up && dst > path) {
        while (dst > path && dst[-1] != '/') {
          --dst;
        }
        if (dst > path) {
          --dst;
        }
      }
      if (*src != '/') {
        *dst++ = '/';
      }
    } else {
      *dst++ = '/';
      memmove(dst, part, len);
      dst += len;
    }
  }
  memmove(dst, src, strlen(src) + 1);
}
}  // namespace

bool Url::Parse(const char *text) {
  if (!text || !uriCharacters(text)) {
    return false;
  }
  if (!strncasecmp(text, "tcp://", 6)) {
    scheme = Tcp;
    text += 6;
  } else if (!strncasecmp(text, "telnet://", 9)) {
    scheme = Telnet;
    text += 9;
  } else if (!strncasecmp(text, "http://", 7)) {
    scheme = Http;
    text += 7;
  } else if (!strncasecmp(text, "https://", 8)) {
    scheme = Https;
    text += 8;
  } else {
    return false;
  }
  unsigned n = 0;
  while (alpha(*text) || digit(*text) || *text == '-' || *text == '.') {
    if (n == sizeof host - 1) {
      return false;
    }
    host[n++] = *text++;
  }
  if (!n) {
    return false;
  }
  host[n] = 0;
  for (const char *label = host; *label;) {
    unsigned size = strcspn(label, ".");
    if (!size || size > 63 || label[0] == '-' || label[size - 1] == '-') {
      return false;
    }
    label += size;
    if (*label) {
      ++label;
    }
  }
  port = portFor(scheme);
  if (*text == ':') {
    uint64_t parsed;
    if (!number(text + 1, 10, parsed, &text) || !parsed || parsed > 65535) {
      return false;
    }
    port = parsed;
  }
  if (!port || (*text && !strchr("/?#", *text))) {
    return false;
  }
  n = strcspn(text, "#");
  unsigned prefix = *text != '/';
  if (prefix + n >= sizeof path) {
    return false;
  }
  path[0] = '/';
  memcpy(path + prefix, text, n);
  path[prefix + n] = 0;
  return !IsStream() || !strcmp(path, "/");
}

int Url::Authority(char *out, unsigned size) const {
  return port == portFor(scheme) ? snprintf(out, size, "%s", host)
                                 : snprintf(out, size, "%s:%u", host, port);
}

bool Url::Redirect(const char *location) {
  if (!location || !*location || !uriCharacters(location)) {
    return false;
  }
  Url next = *this;
  char buf[sizeof path + sizeof host + 32];
  unsigned prefix = strcspn(location, "/?#:");
  if (location[prefix] == ':' || !strncmp(location, "//", 2)) {
    if (location[0] == '/') {
      int n = snprintf(buf, sizeof buf, "%s:%s",
                       scheme == Https ? "https" : "http", location);
      if (n < 0 || (unsigned)n >= sizeof buf) {
        return false;
      }
      location = buf;
    }
    if (!next.Parse(location) || next.IsStream() ||
        (scheme == Https && next.scheme != Https)) {
      return false;
    }
  } else {
    unsigned n = strcspn(location, "#");
    unsigned keep = strcspn(path, "?");
    if (*location == '#') {
      return true;
    }
    if (*location == '/') {
      keep = 0;
    } else if (*location != '?') {
      while (keep && path[keep - 1] != '/') {
        --keep;
      }
    }
    if (keep + n >= sizeof path) {
      return false;
    }
    memcpy(next.path + keep, location, n);
    next.path[keep + n] = 0;
  }
  normalise(next.path);
  *this = next;
  return true;
}

bool Response::Feed(unsigned char byte) {
  if (state == Done || state == Redirect || state == Failed) {
    return false;
  }
  switch (phase) {
    case Plain:
      return true;
    case Fixed:
    case Chunk:
      if (!--remaining) {
        if (phase == Fixed) {
          state = Done;
        } else {
          phase = CR;
        }
      }
      return true;
    case CR:
      if (byte != '\r') {
        state = Failed;
      } else {
        phase = LF;
      }
      break;
    case LF:
      if (byte != '\n') {
        state = Failed;
      } else {
        phase = Size;
      }
      break;
    default:
      if (phase != Size && ++metadata > 32768) {
        state = Failed;
      } else if (cr) {
        line[length] = 0;
        if (byte != '\n' || !Line()) {
          state = Failed;
        }
        cr = false;
        length = 0;
      } else if (byte == '\r') {
        cr = true;
      } else if ((byte < 32 && byte != '\t') || byte == 127 ||
                 length == sizeof line - 1) {
        state = Failed;
      } else {
        line[length++] = byte;
      }
  }
  return false;
}

bool Response::Line() {
  if (phase == Status) {
    if (length < 12 ||
        (strncmp(line, "HTTP/1.1 ", 9) && strncmp(line, "HTTP/1.0 ", 9)) ||
        !digit(line[9]) || !digit(line[10]) || !digit(line[11]) ||
        (line[12] && line[12] != ' ')) {
      return false;
    }
    code = (line[9] - '0') * 100 + (line[10] - '0') * 10 + line[11] - '0';
    phase = Fields;
    return true;
  }
  if (phase == Size) {
    const char *end;
    if (!number(line, 16, remaining, &end) || (*end && *end != ';')) {
      return false;
    }
    phase = remaining ? Chunk : Trailers;
    return true;
  }
  if (!length) {
    if (phase == Trailers) {
      state = Done;
      return true;
    }
    if (code >= 100 && code < 200 && code != 101) {
      phase = Status;
      location[0] = 0;
      return !chunked && !hasLength;
    }
    if (code == 301 || code == 302 || code == 303 || code == 307 ||
        code == 308) {
      state = Redirect;
      return location[0] != 0;
    }
    if (code < 200 || code >= 300 || (hasLength && chunked)) {
      return false;
    }
    state =
        code == 204 || code == 205 || (hasLength && !remaining) ? Done : Body;
    phase = chunked ? Size : hasLength ? Fixed : Plain;
    return true;
  }
  char *value = strchr(line, ':');
  if (!value || value == line) {
    return false;
  }
  for (char *p = line; p != value; ++p) {
    if (!alpha(*p) && !digit(*p) && !strchr("!#$%&'*+-.^_`|~", *p)) {
      return false;
    }
  }
  *value++ = 0;
  while (*value == ' ' || *value == '\t') {
    ++value;
  }
  char *end = value + strlen(value);
  while (end > value && (end[-1] == ' ' || end[-1] == '\t')) {
    --end;
  }
  *end = 0;
  if (phase == Trailers) {
    return true;
  }
  if (!strcasecmp(line, "Content-Length")) {
    const char *tail;
    if (hasLength || !number(value, 10, remaining, &tail) || *tail) {
      return false;
    }
    hasLength = true;
  } else if (!strcasecmp(line, "Transfer-Encoding")) {
    if (chunked || strcasecmp(value, "chunked")) {
      return false;
    }
    chunked = true;
  } else if (!strcasecmp(line, "Location")) {
    if (location[0] || strlen(value) >= sizeof location) {
      return false;
    }
    strcpy(location, value);
  }
  return true;
}

void Response::End() {
  if (state != Done) {
    state = state == Body && phase == Plain ? Done : Failed;
  }
}

bool TelnetCodec::Feed(unsigned char byte, unsigned char reply[3],
                       unsigned &count) {
  count = 0;
  switch (phase) {
    case Data:
      if (byte != 255) {
        return true;
      }
      phase = Command;
      break;
    case Command:
      phase = Data;
      if (byte == 255) {
        return true;
      }
      if (byte == 250) {
        phase = Sub;
      }
      if (byte >= 251 && byte <= 254) {
        phase = Option;
        verb = byte;
      }
      break;
    case Option: {
      bool ours = verb >= 253, enable = verb == 251 || verb == 253;
      unsigned &options = ours ? local : remote;
      unsigned bit = byte < 4 ? 1u << byte : 0;
      bool accept = byte == 0 || byte == 3 || (!ours && byte == 1);
      bool enabled = (options & bit) != 0;
      if ((enable && !enabled) || (!enable && enabled)) {
        bool yes = enable && accept;
        if (yes) {
          options |= bit;
        } else {
          options &= ~bit;
        }
        reply[0] = 255;
        reply[1] = ours ? (yes ? 251 : 252) : (yes ? 253 : 254);
        reply[2] = byte;
        count = 3;
      }
      phase = Data;
      break;
    }
    case Sub:
      if (byte == 255) {
        phase = SubCommand;
      }
      break;
    case SubCommand:
      phase = byte == 240 ? Data : Sub;
      break;
  }
  return false;
}
}  // namespace FujiNet
