// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Direct UDP readiness; RFC 5905 base header, no external programs. */
#include "plugins/ntp/src/ntp_readiness.h"
#include <sys/socket.h>
#include <sys/random.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>

namespace dang::ntp {
bool ProbeLocalNtp(const std::string& address, std::uint16_t port,
                   std::chrono::milliseconds timeout, NtpReadiness* result,
                   std::string* error) {
  if (result) *result = {};
  if (error) error->clear();
  const auto fail = [error](const char* message) {
    if (error) *error = message;
    return false;
  };
  if (!result || (address != "127.0.0.1" && address != "::1") ||
      port == 0 || timeout.count() < 1 || timeout.count() > 30000)
    return fail("invalid local NTP readiness parameters");
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  const bool ipv6 = address == "::1";
  const int fd = socket(ipv6 ? AF_INET6 : AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return fail("cannot create local NTP socket");
  struct Close { int fd; ~Close() { close(fd); } } guard{fd};
  if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0 ||
      fcntl(fd, F_SETFL, O_NONBLOCK) < 0)
    return fail("cannot isolate local NTP socket");
  sockaddr_in v4{};
  sockaddr_in6 v6{};
  v4.sin_family = AF_INET;
  v4.sin_port = htons(port);
  v4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  v6.sin6_family = AF_INET6;
  v6.sin6_port = htons(port);
  v6.sin6_addr = in6addr_loopback;
  if (connect(fd, ipv6 ? reinterpret_cast<sockaddr*>(&v6)
                       : reinterpret_cast<sockaddr*>(&v4),
              ipv6 ? sizeof(v6) : sizeof(v4)) < 0)
    return fail("cannot connect local NTP endpoint");
  std::array<unsigned char, 48> request{};
  request[0] = 0x23;  // LI=0, version=4, client mode=3.
  // A current NTP-era timestamp with an unpredictable fraction correlates the
  // response. No offset calculations or clock adjustments are performed.
  const auto unix_seconds = std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
  const auto seconds = static_cast<std::uint32_t>(unix_seconds + 2208988800LL);
  for (unsigned i = 0; i < 4; ++i)
    request[40 + i] = static_cast<unsigned char>(seconds >> (24 - 8 * i));
  if (getentropy(request.data() + 44, 4) < 0)
    return fail("cannot generate local NTP correlation timestamp");
  if (send(fd, request.data(), request.size(), 0) != 48)
    return fail("cannot send local NTP query");
  for (;;) {
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) return fail("local NTP readiness timed out");
    const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - now);
    pollfd pending{fd, POLLIN, 0};
    const int ready = poll(&pending, 1, static_cast<int>(remaining.count()));
    if (ready < 0 && errno == EINTR) continue;
    if (ready < 0) return fail("cannot wait for local NTP reply");
    if (ready == 0) continue;
    // One extra byte catches oversized datagrams even when recv truncates them.
    std::array<unsigned char, 49> reply{};
    const auto received = recv(fd, reply.data(), reply.size(), 0);
    if (received < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
      continue;
    if (received < 0) return fail("local NTP endpoint did not respond");
    if (std::chrono::steady_clock::now() >= deadline)
      return fail("local NTP readiness timed out");
    // Base ntpd encodes its unsynchronized startup state as stratum 0 / INIT,
    // with LI=3. It is endpoint responsiveness only, never usable clock data.
    // Permit precisely that benign status, not RATE/DENY/RSTR or unknown KoDs.
    const bool initializing = received == 48 && reply[1] == 0 &&
        (reply[0] >> 6) == 3 && std::memcmp(reply.data() + 12, "INIT", 4) == 0;
    if (received != 48 || (reply[0] & 0x3fU) != 0x24U ||
        (reply[1] == 0 && !initializing) || reply[1] > 16 ||
        !std::equal(request.begin() + 40, request.end(), reply.begin() + 24) ||
        std::all_of(reply.begin() + 32, reply.begin() + 40,
                    [](unsigned char b) { return b == 0; }) ||
        std::all_of(reply.begin() + 40, reply.begin() + 48,
                    [](unsigned char b) { return b == 0; }))
      return fail("invalid or uncorrelated local NTP response");
    result->leap_indicator = reply[0] >> 6;
    result->stratum = reply[1];
    result->synchronized = result->leap_indicator != 3 && result->stratum < 16;
    return true;
  }
}
}  // namespace dang::ntp
