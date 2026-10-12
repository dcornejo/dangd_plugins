// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Fake loopback NTP responders; no daemon, privilege, or clock changes. */
#include "plugins/ntp/src/ntp_readiness.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <poll.h>
#include <unistd.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <thread>

namespace {
using namespace std::chrono_literals;
class Endpoint {
 public:
  explicit Endpoint(bool ipv6 = false) {
    fd = socket(ipv6 ? AF_INET6 : AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sockaddr_in6 b{};
    b.sin6_family = AF_INET6;
    b.sin6_addr = in6addr_loopback;
    if (fd < 0 || bind(fd, ipv6 ? reinterpret_cast<sockaddr*>(&b)
                               : reinterpret_cast<sockaddr*>(&a),
                       ipv6 ? sizeof(b) : sizeof(a)) < 0) return;
    sockaddr_storage bound{};
    socklen_t length = sizeof(bound);
    if (getsockname(fd, reinterpret_cast<sockaddr*>(&bound), &length) < 0) return;
    port = ntohs(ipv6 ? reinterpret_cast<sockaddr_in6*>(&bound)->sin6_port
                     : reinterpret_cast<sockaddr_in*>(&bound)->sin_port);
  }
  ~Endpoint() { if (worker.joinable()) worker.join(); if (fd >= 0) close(fd); }
  void Reply(int variant) {
    worker = std::thread([this, variant] {
      pollfd pending{fd, POLLIN, 0};
      if (poll(&pending, 1, 1000) <= 0) return;
      std::array<unsigned char, 48> query{};
      sockaddr_storage peer{};
      socklen_t length = sizeof(peer);
      if (recvfrom(fd, query.data(), query.size(), 0,
                   reinterpret_cast<sockaddr*>(&peer), &length) != 48) return;
      std::array<unsigned char, 80> reply{};
      reply[0] = 0x24;
      reply[1] = 8;
      std::copy(query.begin() + 40, query.end(), reply.begin() + 24);
      reply[32] = reply[40] = 1;
      std::size_t size = 48;
      switch (variant) {
        case 1: reply[0] |= 0xc0; reply[1] = 16; break;
        case 2: reply[24] ^= 1; break;
        case 3: reply[0] = 0x23; break;
        case 4: reply[0] = 0x1c; break;
        case 5: reply[1] = 0; break;
        case 6: reply[1] = 17; break;
        case 7: reply[32] = 0; break;
        case 8: reply[40] = 0; break;
        case 9: size = 47; break;
        case 10: size = 80; break;
        case 11: reply[0] |= 0xc0; break;
        case 12: reply[1] = 16; break;
        case 13: reply[0] |= 0xc0; reply[1] = 0;
          std::copy_n("INIT", 4, reply.begin() + 12); break;
        case 14: reply[1] = 0;
          std::copy_n("INIT", 4, reply.begin() + 12); break;
        case 15: reply[0] |= 0xc0; reply[1] = 0;
          std::copy_n("RATE", 4, reply.begin() + 12); break;
        case 16: reply[0] |= 0xc0; reply[1] = 0;
          std::copy_n("DENY", 4, reply.begin() + 12); break;
        case 17: reply[0] |= 0xc0; reply[1] = 0;
          std::copy_n("RSTR", 4, reply.begin() + 12); break;
        case 18: reply[0] |= 0xc0; reply[1] = 0; reply[24] ^= 1;
          std::copy_n("INIT", 4, reply.begin() + 12); break;
        case 19: reply[0] |= 0xc0; reply[1] = 0; reply[32] = 0;
          std::copy_n("INIT", 4, reply.begin() + 12); break;
        case 20: reply[0] |= 0xc0; reply[1] = 0; reply[40] = 0;
          std::copy_n("INIT", 4, reply.begin() + 12); break;
        case 21: reply[0] |= 0xc0; reply[1] = 0; size = 80;
          std::copy_n("INIT", 4, reply.begin() + 12); break;
        default: break;
      }
      (void)sendto(fd, reply.data(), size, 0,
                   reinterpret_cast<sockaddr*>(&peer), length);
    });
  }
  int fd = -1;
  std::uint16_t port = 0;
  std::thread worker;
};
TEST(NtpReadiness, ValidReplyAndSynchronizationAreDistinct) {
  for (const int variant : {0, 1, 11, 12, 13}) {
    Endpoint endpoint;
    ASSERT_NE(endpoint.port, 0);
    endpoint.Reply(variant);
    dang::ntp::NtpReadiness result;
    std::string error;
    ASSERT_TRUE(dang::ntp::ProbeLocalNtp("127.0.0.1", endpoint.port, 500ms, &result, &error)) << error;
    EXPECT_EQ(result.synchronized, variant == 0);
    EXPECT_TRUE(error.empty());
    EXPECT_EQ(result.stratum, variant == 13 ? 0U : (variant == 1 || variant == 12 ? 16U : 8U));
  }
}
TEST(NtpReadiness, IPv6Loopback) {
  Endpoint endpoint(true);
  ASSERT_NE(endpoint.port, 0);
  endpoint.Reply(0);
  dang::ntp::NtpReadiness result;
  std::string error;
  ASSERT_TRUE(dang::ntp::ProbeLocalNtp("::1", endpoint.port, 500ms, &result, &error)) << error;
  EXPECT_TRUE(result.synchronized);
}
TEST(NtpReadiness, MalformedAndUncorrelatedRepliesFailClosed) {
  for (const int variant : {2,3,4,5,6,7,8,9,10,14,15,16,17,18,19,20,21}) {
    SCOPED_TRACE(variant);
    Endpoint endpoint;
    ASSERT_NE(endpoint.port, 0);
    endpoint.Reply(variant);
    dang::ntp::NtpReadiness result{1, 8, true};
    std::string error;
    EXPECT_FALSE(dang::ntp::ProbeLocalNtp("127.0.0.1", endpoint.port, 500ms, &result, &error));
    EXPECT_FALSE(result.synchronized);
    EXPECT_EQ(result.stratum, 0U);
    EXPECT_FALSE(error.empty());
  }
}
TEST(NtpReadiness, SilentEndpointHasBoundedDeadline) {
  Endpoint endpoint;
  ASSERT_NE(endpoint.port, 0);
  dang::ntp::NtpReadiness result;
  std::string error;
  const auto start = std::chrono::steady_clock::now();
  EXPECT_FALSE(dang::ntp::ProbeLocalNtp("127.0.0.1", endpoint.port, 20ms, &result, &error));
  EXPECT_LT(std::chrono::steady_clock::now() - start, 1s);
  EXPECT_EQ(error, "local NTP readiness timed out");
}
TEST(NtpReadiness, RejectsRemoteEndpointsAndInvalidArgumentsBeforeIo) {
  dang::ntp::NtpReadiness result;
  std::string error;
  for (const auto* address : {"192.0.2.1", "localhost", "127.0.0.2", "::ffff:127.0.0.1"})
    EXPECT_FALSE(dang::ntp::ProbeLocalNtp(address, 123, 100ms, &result, &error));
  EXPECT_FALSE(dang::ntp::ProbeLocalNtp("::1", 0, 100ms, &result, &error));
  EXPECT_FALSE(dang::ntp::ProbeLocalNtp("::1", 123, 0ms, &result, &error));
  EXPECT_FALSE(dang::ntp::ProbeLocalNtp("::1", 123, 30001ms, &result, &error));
  EXPECT_FALSE(dang::ntp::ProbeLocalNtp("::1", 123, 100ms, nullptr, &error));
}
}  // namespace
