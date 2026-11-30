//
// network.cpp - the FujiNet stream task and emulator-facing queues.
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
// Sources: BMA800XL
// modem/network services; Circle CSocket, CDNSClient, CScheduler and CSpinLock.
//

#include "network.h"
#include "protocol.h"
#include "tls.h"
#include "../host.h"
#include <circle/net/dnsclient.h>
#include <circle/net/in.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/netdevice.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/task.h>
#include <circle/spinlock.h>
#include <circle/timer.h>
#include <stdio.h>
#include <string.h>

namespace {
using namespace FujiNet;

struct Guard {
  explicit Guard(CSpinLock &l) : lock(l) { lock.Acquire(); }

  ~Guard() { lock.Release(); }

  CSpinLock &lock;
};

template <unsigned Size> struct Queue {
  unsigned Used() const { return head - tail; }

  unsigned Free() const { return Size - Used(); }

  unsigned Put(const unsigned char *p, unsigned n) {
    if (n > Free()) {
      n = Free();
    }
    unsigned first = Size - head % Size;
    if (first > n) {
      first = n;
    }
    if (n) {
      memcpy(bytes + head % Size, p, first);
      memcpy(bytes, p + first, n - first);
      head += n;
    }
    return n;
  }

  unsigned Get(unsigned char *p, unsigned n) {
    if (n > Used()) {
      n = Used();
    }
    unsigned first = Size - tail % Size;
    if (first > n) {
      first = n;
    }
    if (n) {
      memcpy(p, bytes + tail % Size, first);
      memcpy(p + first, bytes, n - first);
      tail += n;
    }
    return n;
  }

  void Clear() { tail = head; }

private:
  unsigned head = 0, tail = 0;
  unsigned char bytes[Size];
};

class NetworkTask : public CTask {
public:
  explicit NetworkTask(CNetSubSystem *net) : CTask(128 * 1024), network(net) {
    SetName("fujinet");
  }

  bool Open(const char *text) {
    Url url;
    if (!url.Parse(text)) {
      return false;
    }
    Guard guard(lock);
    ++generation;
    requested = url;
    state = HOST_FUJINET_CONNECTING;
    rx.Clear();
    tx.Clear();
    return true;
  }

  void Close() {
    Guard guard(lock);
    ++generation;
    state = HOST_FUJINET_CLOSED;
    rx.Clear();
    tx.Clear();
  }

  int Status(unsigned *avail) {
    Guard guard(lock);
    if (avail) {
      *avail = rx.Used();
    }
    return rx.Used() ? HOST_FUJINET_CONNECTED : state;
  }

  unsigned Read(unsigned char *p, unsigned n) {
    Guard guard(lock);
    return p ? rx.Get(p, n) : 0;
  }

  unsigned Write(const unsigned char *p, unsigned n) {
    Guard guard(lock);
    return p && state == HOST_FUJINET_CONNECTED && requested.IsStream()
               ? tx.Put(p, n)
               : 0;
  }

  void Run() override {
    for (;;) {
      unsigned id;
      Url url;
      bool start;
      {
        Guard guard(lock);
        id = generation;
        start = state == HOST_FUJINET_CONNECTING;
        if (start) {
          url = requested;
        }
      }
      if (start) {
        int result = Session(id, url);
        Guard guard(lock);
        if (generation == id) {
          state = result;
        }
      }
      CScheduler::Get()->MsSleep(5);
    }
  }

private:
  bool Current(unsigned id) {
    Guard guard(lock);
    return generation == id;
  }

  bool CanReceive(unsigned id) {
    Guard guard(lock);
    return generation == id && rx.Free() >= FRAME_BUFFER_SIZE;
  }

  void Publish(unsigned id, int newState, const unsigned char *p, unsigned n) {
    Guard guard(lock);
    if (generation == id) {
      if (n) {
        rx.Put(p, n);
      }
      state = newState;
    }
  }

  static void Pause() { CScheduler::Get()->MsSleep(1); }

  static bool Within(unsigned stamp) {
    return CTimer::Get()->GetTicks() - stamp < 30 * HZ;
  }

  static int Receive(CSocket &socket, Tls *tls, unsigned char *p) {
    if (tls) {
      return tls->Read(p, FRAME_BUFFER_SIZE);
    }
    int n = socket.Receive(p, FRAME_BUFFER_SIZE, MSG_DONTWAIT);
    if (n == -NET_ERROR_CONNECTION_RESET) {
      return StreamEnd;
    }
    return n < 0 ? StreamError : n;
  }

  int Session(unsigned id, Url &url) {
    if (!network->IsRunning() ||
        network->GetConfig()->GetIPAddress()->IsNull()) {
      return HOST_FUJINET_ERROR;
    }
    for (unsigned hop = 0; hop <= 5 && Current(id); ++hop) {
      CDNSClient dns(network);
      CIPAddress address;
      if (!dns.Resolve(url.host, &address) || !Current(id)) {
        break;
      }
      CSocket socket(network, IPPROTO_TCP);
      if (socket.Connect(address, url.port) < 0 || !Current(id)) {
        break;
      }
      if (url.IsStream()) {
        return Stream(id, socket, url.scheme == Url::Telnet);
      }
      Response response;
      int result;
      if (url.scheme == Url::Https) {
        Tls tls(socket);
        if (!tls.Setup(url.host)) {
          break;
        }
        unsigned start = CTimer::Get()->GetTicks();
        int ready;
        while (!(ready = tls.Handshake()) && Current(id) && Within(start)) {
          Pause();
        }
        if (ready != 1 || !Current(id)) {
          break;
        }
        result = Http(id, socket, &tls, url, response);
      } else {
        result = Http(id, socket, nullptr, url, response);
      }
      if (response.state != Response::Redirect) {
        return result;
      }
      if (!url.Redirect(response.location)) {
        break;
      }
    }
    return HOST_FUJINET_ERROR;
  }

  int Http(unsigned id, CSocket &socket, Tls *tls, const Url &url,
           Response &resp) {
    char host[sizeof url.host + 8],
        request[sizeof url.path + sizeof host + 128];
    url.Authority(host, sizeof host);
    int length = snprintf(request, sizeof request,
                          "GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n"
                          "Accept-Encoding: identity\r\n\r\n",
                          url.path, host);
    if (length <= 0 || (unsigned)length >= sizeof request) {
      return HOST_FUJINET_ERROR;
    }
    unsigned start = CTimer::Get()->GetTicks();
    for (int sent = 0; sent < length;) {
      if (!Current(id) || !Within(start)) {
        return HOST_FUJINET_ERROR;
      }
      auto p = reinterpret_cast<const unsigned char *>(request + sent);
      int n = tls ? tls->Write(p, length - sent)
                  : SocketWrite(socket, p, length - sent);
      if (n < 0) {
        return HOST_FUJINET_ERROR;
      }
      sent += n;
      if (!n) {
        Pause();
      }
    }
    unsigned char frame[FRAME_BUFFER_SIZE];
    unsigned burst = 0;
    while (Current(id)) {
      if (!CanReceive(id)) {
        // The Atari may wait for a key before reading the next page.
        start = CTimer::Get()->GetTicks();
        Pause();
        continue;
      }
      if (!Within(start)) {
        break;
      }
      int n = Receive(socket, tls, frame);
      if (n == StreamEnd) {
        resp.End();
        break;
      }
      if (n < 0) {
        break;
      }
      if (!n) {
        Pause();
        continue;
      }
      start = CTimer::Get()->GetTicks();
      unsigned used = 0;
      for (int i = 0; i < n; ++i) {
        if (resp.Feed(frame[i])) {
          frame[used++] = frame[i];
        }
      }
      if (resp.state == Response::Body || used) {
        Publish(id, HOST_FUJINET_CONNECTED, frame, used);
      }
      if (resp.state != Response::Headers && resp.state != Response::Body) {
        break;
      }
      if (++burst % 16 == 0) {
        CScheduler::Get()->Yield();
      }
    }
    return resp.state == Response::Done ? HOST_FUJINET_EOF : HOST_FUJINET_ERROR;
  }

  int Stream(unsigned id, CSocket &socket, bool telnet) {
    Publish(id, HOST_FUJINET_CONNECTED, nullptr, 0);
    TelnetCodec codec;
    unsigned char frame[FRAME_BUFFER_SIZE], out[FRAME_BUFFER_SIZE + 3];
    unsigned used = 0, sent = 0;
    unsigned burst = 0;
    while (Current(id)) {
      if (sent == used) {
        sent = 0;
        unsigned n = 0;
        {
          Guard guard(lock);
          if (generation != id) {
            return HOST_FUJINET_CLOSED;
          }
          if (telnet) {
            n = tx.Get(frame, sizeof frame / 2);
            used = 0;
          } else {
            used = tx.Get(out, FRAME_BUFFER_SIZE);
          }
        }
        for (unsigned i = 0; i < n; ++i) {
          out[used++] = frame[i];
          if (frame[i] == 255) {
            out[used++] = 255;
          }
        }
      }
      if (used != sent) {
        int n = SocketWrite(socket, out + sent, used - sent);
        if (n < 0) {
          return HOST_FUJINET_ERROR;
        }
        sent += n;
        if (used != sent) {
          Pause();
          continue;
        }
      }
      used = sent = 0;
      int n = CanReceive(id) ? Receive(socket, nullptr, frame) : 0;
      if (n == StreamEnd) {
        return HOST_FUJINET_EOF;
      }
      if (n < 0) {
        return HOST_FUJINET_ERROR;
      }
      if (!n) {
        Pause();
        continue;
      }
      unsigned payload = n;
      if (telnet) {
        payload = 0;
        for (int i = 0; i < n; ++i) {
          unsigned count;
          if (codec.Feed(frame[i], out + used, count)) {
            frame[payload++] = frame[i];
          }
          used += count;
        }
      }
      Publish(id, HOST_FUJINET_CONNECTED, frame, payload);
      if (++burst % 16 == 0) {
        CScheduler::Get()->Yield();
      }
    }
    return HOST_FUJINET_CLOSED;
  }

  CNetSubSystem *network;
  CSpinLock lock{TASK_LEVEL};
  unsigned generation = 0;
  int state = HOST_FUJINET_CLOSED;
  Url requested{};
  Queue<32768> rx;
  Queue<4096> tx;
};

NetworkTask *service;

NetworkTask *Get() { return __atomic_load_n(&service, __ATOMIC_ACQUIRE); }
}  // namespace

void StartFujiNet(CNetSubSystem *network) {
  __atomic_store_n(&service, new NetworkTask(network), __ATOMIC_RELEASE);
}

extern "C" {
int host_fujinet_open(const char *url) {
  NetworkTask *task = Get();
  return task && task->Open(url);
}

int host_fujinet_status(unsigned *available) {
  NetworkTask *task = Get();
  if (task) {
    return task->Status(available);
  }
  if (available) {
    *available = 0;
  }
  return HOST_FUJINET_CLOSED;
}

unsigned host_fujinet_read(unsigned char *data, unsigned size) {
  NetworkTask *task = Get();
  return task ? task->Read(data, size) : 0;
}

unsigned host_fujinet_write(const unsigned char *data, unsigned size) {
  NetworkTask *task = Get();
  return task ? task->Write(data, size) : 0;
}

void host_fujinet_close() {
  NetworkTask *task = Get();
  if (task) {
    task->Close();
  }
}
}
