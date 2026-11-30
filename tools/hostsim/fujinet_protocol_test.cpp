//
// fujinet_protocol_test.cpp - host tests for FujiNet protocols.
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
// Sources: RFC 3986, RFC 9112 and RFC 854.
//

#include "../../src/fujinet/protocol.h"
#include <cassert>
#include <cstring>
#include <string>

using namespace FujiNet;

static std::string feed(Response &r, const std::string &wire) {
  std::string body;
  for (unsigned char c : wire) {
    if (r.Feed(c)) {
      body += c;
    }
  }
  return body;
}

int main() {
  Url url;
  assert(url.Parse("HTTPS://example.test:8443/a/b/file?old#fragment"));
  char authority[64];
  url.Authority(authority, sizeof authority);
  assert(!strcmp(authority, "example.test:8443"));
  assert(url.Redirect("../c/./d?query=../x#frag") &&
         !strcmp(url.path, "/a/c/d?query=../x"));
  assert(url.Redirect("?new") && !strcmp(url.path, "/a/c/d?new"));
  assert(url.Redirect("//other.test?x") && !strcmp(url.host, "other.test") &&
         url.port == 443 && !strcmp(url.path, "/?x"));
  assert(!url.Redirect("http://insecure.test"));
  assert(!url.Redirect("telnet://bbs.test"));
  assert(!url.Parse("http://user@host/"));
  assert(!url.Parse("telnet://host:65536"));
  assert(!url.Parse("http://host/a\r\nX:injected"));
  assert(url.Parse("TeLnEt://bbs.test:23/"));
  assert(url.Parse("TCP://irc.libera.chat:6667") && url.scheme == Url::Tcp &&
         url.port == 6667 && !strcmp(url.host, "irc.libera.chat"));
  assert(url.Parse("tcp://127.0.0.1:1234/"));
  assert(!url.Parse("tcp://irc.test"));
  assert(!url.Parse("tcp://irc.test:6667/channel"));
  assert(url.Parse("http://example.test/"));
  assert(!url.Redirect("tcp://irc.test:6667"));

  Response chunk;
  assert(feed(chunk, "HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\n"
                     "transfer-encoding:\tChunked\r\n\r\n3;x=y\r\n")
             .empty());
  assert(feed(chunk, std::string("a\0b\r\n1\r\nc\r\n0\r\nT: y\r\n\r\n", 22)) ==
         std::string("a\0bc", 4));
  assert(chunk.state == Response::Done);
  Response eof;
  assert(feed(eof, "HTTP/1.0 200 OK\r\n\r\nabc") == "abc");
  eof.End();
  assert(eof.state == Response::Done);
  Response bad;
  assert(feed(bad, "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nabc") == "abc");
  bad.End();
  assert(bad.state == Response::Failed);
  Response fixed;
  assert(feed(fixed, "HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\nabc") ==
         "ab");
  assert(fixed.state == Response::Done);
  Response redirect;
  feed(redirect,
       "HTTP/1.1 307 Temporary Redirect\r\nLocation: ../two  \r\n\r\nunused");
  assert(redirect.state == Response::Redirect &&
         !strcmp(redirect.location, "../two"));
  for (const char *malformed :
       {"Transfer-Encoding: gzip\r\n\r\n",
        "Transfer-Encoding: chunked\r\nContent-Length: 0\r\n\r\n",
        "Transfer-Encoding: chunked\r\n\r\n1\r\nx!\n",
        "Content-Length: 18446744073709551616\r\n\r\n",
        "Content-Length: -1\r\n\r\n", "Content-Length: 0\n\n"}) {
    Response r;
    feed(r, std::string("HTTP/1.1 200 OK\r\n") + malformed);
    assert(r.state == Response::Failed);
  }
  TelnetCodec telnet;
  const unsigned char in[] = {'A', 255, 251, 1,   255, 251, 1,   255,
                              253, 42,  255, 250, 42,  '!', 255, 255,
                              240, 255, 240, 255, 255, 'B'};
  std::string data, replies;
  for (unsigned char c : in) {
    unsigned char reply[3];
    unsigned n;
    if (telnet.Feed(c, reply, n)) {
      data += c;
    }
    replies.append(reinterpret_cast<const char *>(reply), n);
  }
  assert(data == std::string("A\xff"
                             "B",
                             3));
  assert(replies == std::string("\xff\xfd\x01\xff\xfc\x2a", 6));
}
