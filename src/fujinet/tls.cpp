//
// tls.cpp - TLS connections using SD card trust anchors and Circle time.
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
// Sources: Mbed TLS 2.28 ssl.h and x509_crt.h, circle-mbedtls entropy
// and threading modules, Circle CSocket and CTimer, BMA800XL sd_fs.h.
//

#include "tls.h"
#include "../sdcard/sd_fs.h"
#include <circle-mbedtls/entropymodule.h>
#include <circle-mbedtls/threadingmodule.h>
#include <circle/logger.h>
#include <circle/net/in.h>
#include <circle/net/socket.h>
#include <circle/netdevice.h>
#include <circle/timer.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace FujiNet {
int SocketWrite(CSocket &socket, const unsigned char *data, unsigned size) {
  CSocket::TStatus status = socket.GetStatus();
  if (!status.bConnected) {
    return StreamError;
  }
  if (!status.bTxReady) {
    return 0;
  }
  int n = socket.Send(data, size, MSG_DONTWAIT);
  return n < 0 ? StreamError : n;
}

namespace {
bool LoadRoots(mbedtls_x509_crt &roots) {
  sd_file *file = sd_open("/fujinet-ca.pem", SD_READ);
  if (!file) {
    CLogger::Get()->Write("fujinet", LogWarning,
                          "HTTPS needs /fujinet-ca.pem on the SD card");
    return false;
  }
  unsigned size = sd_size(file);
  unsigned char *pem = size && size <= 512 * 1024
                           ? static_cast<unsigned char *>(malloc(size + 1))
                           : 0;
  unsigned got;
  bool ok = pem && sd_read(file, pem, size, &got) == SD_OK && got == size;
  sd_close(file);
  if (ok) {
    pem[size] = 0;
    int parsed = memchr(pem, 0, size)
                     ? -1
                     : mbedtls_x509_crt_parse(&roots, pem, size + 1);
    ok = parsed >= 0 && roots.raw.p && roots.raw.len;
    if (ok && parsed) {
      CLogger::Get()->Write("fujinet", LogWarning,
                            "Ignored %d unrecognised CA entries", parsed);
    }
  }
  free(pem);
  if (!ok) {
    CLogger::Get()->Write("fujinet", LogWarning,
                          "Cannot load roots from /fujinet-ca.pem");
  }
  return ok;
}

uint64_t Stamp(int y, int m, int d, int h, int min, int sec) {
  return (((((uint64_t(y) * 100 + m) * 100 + d) * 100 + h) * 100 + min) * 100 +
          sec);
}

uint64_t Stamp(const mbedtls_x509_time &t) {
  return Stamp(t.year, t.mon, t.day, t.hour, t.min, t.sec);
}

// circle-mbedtls does not build with MBEDTLS_HAVE_TIME_DATE. This callback
// adds date errors to the library's chain and hostname verification result.
int Verify(void *address, mbedtls_x509_crt *cert, int depth, uint32_t *flags) {
  // Mbed TLS 2.28 checks dNSName, not iPAddress. A literal must match an
  // address SAN on the leaf, not a DNS name or the subject's common name.
  if (!depth && address) {
    const mbedtls_x509_sequence *san = &cert->subject_alt_names;
    while (san && !(san->buf.tag == (MBEDTLS_ASN1_CONTEXT_SPECIFIC |
                                     MBEDTLS_X509_SAN_IP_ADDRESS) &&
                    san->buf.len == 4 && !memcmp(san->buf.p, address, 4))) {
      san = san->next;
    }
    if (!san) {
      *flags |= MBEDTLS_X509_BADCERT_CN_MISMATCH;
    }
  }
  time_t seconds = CTimer::Get()->GetUniversalTime();
  struct tm utc;
  if (seconds < 1577836800 || !gmtime_r(&seconds, &utc)) {
    *flags |= MBEDTLS_X509_BADCERT_OTHER;
    return 0;
  }
  uint64_t now = Stamp(utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                       utc.tm_hour, utc.tm_min, utc.tm_sec);
  if (now < Stamp(cert->valid_from)) {
    *flags |= MBEDTLS_X509_BADCERT_FUTURE;
  }
  if (now > Stamp(cert->valid_to)) {
    *flags |= MBEDTLS_X509_BADCERT_EXPIRED;
  }
  return 0;
}

bool Retry(int n) {
  return n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE;
}
}  // namespace

struct Tls::Context {
  explicit Context(CSocket &s) : socket(s) {
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&rng);
    mbedtls_x509_crt_init(&roots);
    mbedtls_ssl_config_init(&config);
    mbedtls_ssl_init(&ssl);
  }

  ~Context() {
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config);
    mbedtls_x509_crt_free(&roots);
    mbedtls_ctr_drbg_free(&rng);
    mbedtls_entropy_free(&entropy);
  }

  static int Send(void *arg, const unsigned char *p, size_t n) {
    Context *self = static_cast<Context *>(arg);
    int sent = SocketWrite(self->socket, p, n);
    if (sent < 0) {
      return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    return sent ? sent : MBEDTLS_ERR_SSL_WANT_WRITE;
  }

  static int Receive(void *arg, unsigned char *p, size_t n) {
    Context *self = static_cast<Context *>(arg);
    if (self->pos == self->used) {
      int got =
          self->socket.Receive(self->frame, sizeof self->frame, MSG_DONTWAIT);
      if (got < 0) {
        return MBEDTLS_ERR_SSL_CONN_EOF;
      }
      if (!got) {
        return MBEDTLS_ERR_SSL_WANT_READ;
      }
      self->pos = 0;
      self->used = got;
    }
    if (n > self->used - self->pos) {
      n = self->used - self->pos;
    }
    memcpy(p, self->frame + self->pos, n);
    self->pos += n;
    return n;
  }

  CircleMbedTLS::CThreadingModule threading;
  CircleMbedTLS::CEntropyModule hardware;
  CSocket &socket;
  unsigned char frame[FRAME_BUFFER_SIZE];
  unsigned char expectedIP[4];
  unsigned pos = 0, used = 0;
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context rng;
  mbedtls_x509_crt roots;
  mbedtls_ssl_config config;
  mbedtls_ssl_context ssl;
};

Tls::Tls(CSocket &socket) : ctx(new Context(socket)) {}

Tls::~Tls() { delete ctx; }

bool Tls::Setup(const char *hostname) {
  if (CTimer::Get()->GetUniversalTime() < 1577836800) {
    CLogger::Get()->Write("fujinet", LogWarning,
                          "HTTPS needs the system clock set (NTP)");
    return false;
  }
  bool literal = !hostname[strspn(hostname, "0123456789.")];
  if (literal) {
    const char *p = hostname;
    for (unsigned i = 0; i < 4; ++i) {
      char *end;
      unsigned long byte = strtoul(p, &end, 10);
      if (end == p || end - p > 3 || (p[0] == '0' && end != p + 1) ||
          byte > 255 || *end != (i == 3 ? '\0' : '.')) {
        return false;
      }
      ctx->expectedIP[i] = byte;
      if (i != 3) {
        p = end + 1;
      }
    }
  }
  if (!LoadRoots(ctx->roots) ||
      mbedtls_ctr_drbg_seed(&ctx->rng, mbedtls_entropy_func, &ctx->entropy,
                            nullptr, 0) ||
      mbedtls_ssl_config_defaults(&ctx->config, MBEDTLS_SSL_IS_CLIENT,
                                  MBEDTLS_SSL_TRANSPORT_STREAM,
                                  MBEDTLS_SSL_PRESET_DEFAULT)) {
    return false;
  }
  mbedtls_ssl_conf_min_version(&ctx->config, MBEDTLS_SSL_MAJOR_VERSION_3,
                               MBEDTLS_SSL_MINOR_VERSION_3);
  mbedtls_ssl_conf_authmode(&ctx->config, MBEDTLS_SSL_VERIFY_REQUIRED);
  mbedtls_ssl_conf_ca_chain(&ctx->config, &ctx->roots, nullptr);
  mbedtls_ssl_conf_verify(&ctx->config, Verify,
                          literal ? ctx->expectedIP : nullptr);
  mbedtls_ssl_conf_rng(&ctx->config, mbedtls_ctr_drbg_random, &ctx->rng);
  if (mbedtls_ssl_setup(&ctx->ssl, &ctx->config) ||
      mbedtls_ssl_set_hostname(&ctx->ssl, literal ? nullptr : hostname)) {
    return false;
  }
  mbedtls_ssl_set_bio(&ctx->ssl, ctx, Context::Send, Context::Receive, nullptr);
  return true;
}

int Tls::Handshake() {
  int n = mbedtls_ssl_handshake(&ctx->ssl);
  if (Retry(n)) {
    return 0;
  }
  uint32_t flags = mbedtls_ssl_get_verify_result(&ctx->ssl);
  if (!n && !flags) {
    return 1;
  }
  CLogger::Get()->Write("fujinet", LogWarning,
                        "TLS handshake failed (%d, verify %x)", n, flags);
  return StreamError;
}

int Tls::Read(unsigned char *p, unsigned size) {
  int n = mbedtls_ssl_read(&ctx->ssl, p, size);
  if (Retry(n)) {
    return 0;
  }
  if (n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
    return StreamEnd;
  }
  return n > 0 ? n : StreamError;
}

int Tls::Write(const unsigned char *p, unsigned size) {
  int n = mbedtls_ssl_write(&ctx->ssl, p, size);
  return Retry(n) ? 0 : n > 0 ? n : StreamError;
}
}  // namespace FujiNet
