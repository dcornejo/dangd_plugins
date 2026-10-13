// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Bounded native descriptor snapshots; no subprocess or mutating signal. */
#include "plugins/common/udp_owner.h"
#include "plugins/common/process_descriptor.h"
#include <cerrno>
#include <cstddef>
#include <cstring>
#if defined(__FreeBSD__)
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/procdesc.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#endif
namespace dang::native {
bool HasLoopbackUdpBinding(const std::vector<UdpBinding>& bindings,
    const std::string& address, std::uint16_t port) {
  if (!port || (address != "127.0.0.1" && address != "::1")) return false;
  const char* wildcard = address == "::1" ? "::" : "0.0.0.0";
  for (const auto& binding : bindings)
    if (binding.port == port && (binding.address == address || binding.address == wildcard))
      return true;
  return false;
}
bool ReadOwnedUdpBindings(const LaunchedProcess& child,
    std::vector<UdpBinding>* bindings, std::string* error) {
  if (error) error->clear();
  auto fail = [&](const char* message) { if (error) *error = message; return false; };
  if (!bindings) return fail("missing UDP binding output");
  bindings->clear();
  if (child.descriptor < 0 || child.pid <= 0) return fail("invalid UDP owner child");
#if defined(__FreeBSD__)
  pid_t pid = -1;
  if (pdgetpid(child.descriptor, &pid) != 0 || pid != child.pid)
    return fail("UDP owner procdesc identity mismatch");
  bool alive = false;
  if (!ProcessDescriptorAlive(child.descriptor, &alive, error)) return false;
  if (!alive) return fail("UDP owner child has exited");
  int mib[] = {CTL_KERN, KERN_PROC, KERN_PROC_FILEDESC, pid};
  constexpr std::size_t limit = 16 * 1024 * 1024;
  std::vector<unsigned char> bytes;
  bool fetched = false;
  for (unsigned attempt = 0; attempt < 3; ++attempt) {
    std::size_t size = 0;
    if (sysctl(mib, 4, nullptr, &size, nullptr, 0) != 0)
      return fail("cannot size UDP owner descriptor snapshot");
    if (!size || size > limit || size > limit - size / 3)
      return fail("UDP owner descriptor snapshot exceeds bounds");
    bytes.resize(size + size / 3);
    size = bytes.size();
    if (sysctl(mib, 4, bytes.data(), &size, nullptr, 0) == 0) {
      if (size > bytes.size()) return fail("invalid UDP owner snapshot length");
      bytes.resize(size); fetched = true; break;
    }
    if (errno != ENOMEM) return fail("cannot read UDP owner descriptor snapshot");
  }
  if (!fetched) return fail("UDP owner descriptor snapshot kept growing");
  std::vector<UdpBinding> result;
  for (std::size_t offset = 0; offset < bytes.size();) {
    int size = 0;
    if (bytes.size() - offset < sizeof(size)) return fail("truncated UDP owner record");
    std::memcpy(&size, bytes.data() + offset, sizeof(size));
    if (size <= 0 || static_cast<std::size_t>(size) < offsetof(kinfo_file, kf_path) + 1 ||
        static_cast<std::size_t>(size) > sizeof(kinfo_file) ||
        static_cast<std::size_t>(size) > bytes.size() - offset)
      return fail("invalid UDP owner descriptor record");
    kinfo_file file{};
    std::memcpy(&file, bytes.data() + offset, static_cast<std::size_t>(size));
    offset += static_cast<std::size_t>(size);
    if (file.kf_type != KF_TYPE_SOCKET || file.kf_fd < 0 ||
        file.kf_sock_type != SOCK_DGRAM || file.kf_sock_protocol != IPPROTO_UDP) continue;
    char address[INET6_ADDRSTRLEN]{};
    std::uint16_t port = 0;
    if (file.kf_sock_domain == AF_INET && file.kf_sa_local.ss_family == AF_INET) {
      sockaddr_in local{}; std::memcpy(&local, &file.kf_sa_local, sizeof(local));
      if (!inet_ntop(AF_INET, &local.sin_addr, address, sizeof(address)))
        return fail("invalid IPv4 UDP owner address");
      port = ntohs(local.sin_port);
    } else if (file.kf_sock_domain == AF_INET6 && file.kf_sa_local.ss_family == AF_INET6) {
      sockaddr_in6 local{}; std::memcpy(&local, &file.kf_sa_local, sizeof(local));
      if (!inet_ntop(AF_INET6, &local.sin6_addr, address, sizeof(address)))
        return fail("invalid IPv6 UDP owner address");
      port = ntohs(local.sin6_port);
    }
    if (port) result.push_back({address, port});
  }
  if (!ProcessDescriptorAlive(child.descriptor, &alive, error)) return false;
  if (!alive) return fail("UDP owner exited during descriptor inspection");
  *bindings = std::move(result);
  return true;
#else
  return fail("native UDP owner inspection requires FreeBSD");
#endif
}
}
