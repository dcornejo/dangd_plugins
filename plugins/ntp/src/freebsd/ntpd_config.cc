// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Side-effect-free exact unicast projection for FreeBSD base ntpd. */
#include "plugins/ntp/src/freebsd/ntpd_config.h"
// FreeBSD does not expose address families or IPv6 definitions transitively
// from arpa/inet.h. Include their owning headers explicitly on every platform.
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sstream>
#include <utility>
namespace dang::ntp {
namespace {
bool Fail(const char* message, std::string path, std::string* error,
          std::string* error_path) {
  if (error) *error = message;
  if (error_path) *error_path = std::move(path);
  return false;
}
bool UnicastAddress(const std::string& address) {
  if (address.find('\0') != std::string::npos) return false;
  in_addr v4{};
  in6_addr v6{};
  if (inet_pton(AF_INET, address.c_str(), &v4) == 1) {
    const auto host = ntohl(v4.s_addr);
    // ntpd interprets 127.127.x.x as a reference-clock driver, not a remote
    // source. Never turn modeled remote intent into hardware-clock access.
    return host != 0 && (host >> 24) < 224 &&
           (host & 0xffff0000U) != 0x7f7f0000U;
  }
  return inet_pton(AF_INET6, address.c_str(), &v6) == 1 &&
         !IN6_IS_ADDR_MULTICAST(&v6) && !IN6_IS_ADDR_UNSPECIFIED(&v6) &&
         !IN6_IS_ADDR_V4MAPPED(&v6);
}
}  // namespace
bool RenderNtpdConfig(const Config& config, std::string* fragment,
                      std::string* error, std::string* error_path) {
  if (!fragment) return Fail("missing ntpd configuration output", "/ietf-ntp:ntp",
                             error, error_path);
  fragment->clear();
  if (!config.present) return true;
  if (config.port != 123)
    return Fail("base ntpd listener-port mapping is not implemented",
                "/ietf-ntp:ntp/port", error, error_path);
  if (config.refclock_master_stratum)
    return Fail("base ntpd reference-clock mapping is not implemented",
                "/ietf-ntp:ntp/refclock-master", error, error_path);
  if (config.authentication_enabled || !config.authentication_keys.empty())
    return Fail("base ntpd modeled authentication mapping is not implemented",
                "/ietf-ntp:ntp/authentication", error, error_path);
  if (!config.access_rules.empty())
    return Fail("base ntpd RFC 8519 access-rule mapping is not implemented",
                "/ietf-ntp:ntp/access-rules", error, error_path);
  std::ostringstream out;
  out << "# Managed by the dangd RFC 9249 plugin. Do not edit.\n";
  for (const auto& association : config.unicast) {
    const std::string path = "/ietf-ntp:ntp/unicast-configuration";
    if (!UnicastAddress(association.address))
      return Fail("base ntpd requires a numeric remote unicast address",
                  path + "/address", error, error_path);
    if (association.type != "uc-server" && association.type != "uc-peer")
      return Fail("unsupported base ntpd association mode", path + "/type",
                  error, error_path);
    if (association.common.port != 123)
      return Fail("base ntpd association-port mapping is not implemented",
                  path + "/port", error, error_path);
    if (association.source_interface)
      return Fail("base ntpd association-specific source binding is not implemented",
                  path + "/source", error, error_path);
    if (association.common.key_id)
      return Fail("base ntpd authenticated association mapping is not implemented",
                  path + "/authentication/keyid", error, error_path);
    if (association.common.minpoll < 4 || association.common.minpoll > 17)
      return Fail("base ntpd poll exponents must satisfy 4 <= minpoll <= maxpoll <= 17",
                  path + "/minpoll", error, error_path);
    if (association.common.maxpoll > 17 ||
        association.common.maxpoll < association.common.minpoll)
      return Fail("base ntpd poll exponents must satisfy 4 <= minpoll <= maxpoll <= 17",
                  path + "/maxpoll", error, error_path);
    if (association.common.version != 3 && association.common.version != 4)
      return Fail("base ntpd provider supports modeled NTPv3 or NTPv4 only",
                  path + "/version", error, error_path);
    if (association.type == "uc-peer" && (association.burst || association.iburst))
      return Fail("base ntpd burst options are supported only for servers",
                  path + (association.burst ? "/burst" : "/iburst"), error, error_path);
    out << (association.type == "uc-peer" ? "peer " : "server ")
        << association.address << " minpoll " << association.common.minpoll
        << " maxpoll " << association.common.maxpoll << " version "
        << association.common.version;
    if (association.prefer) out << " prefer";
    if (association.burst) out << " burst";
    if (association.iburst) out << " iburst";
    out << '\n';
  }
  *fragment = std::move(out).str();
  return true;
}
}  // namespace dang::ntp
