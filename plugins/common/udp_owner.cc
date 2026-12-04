// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Bounded native descriptor snapshots; no subprocess or mutating signal.
 */
#include "plugins/common/udp_owner.h"

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <utility>

#include "plugins/common/process_descriptor.h"
#if defined(__linux__)
#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <linux/magic.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/vfs.h>
#include <unistd.h>

#include <charconv>
#endif
#if defined(__FreeBSD__)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/param.h>
#include <sys/procdesc.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#endif
namespace dang::native {
#if defined(__linux__) && defined(SYS_pidfd_getfd)
namespace {
struct Fd {
  explicit Fd(int fd) : value(fd) {}
  Fd(const Fd&) = delete;
  Fd& operator=(const Fd&) = delete;
  ~Fd() {
    if (value >= 0) close(value);
  }
  int value;
};
struct Directory {
  explicit Directory(DIR* directory) : value(directory) {}
  Directory(const Directory&) = delete;
  Directory& operator=(const Directory&) = delete;
  DIR* value;
  ~Directory() {
    if (value) closedir(value);
  }
};
bool Procfs(int fd) {
  struct statfs filesystem{};
  return fd >= 0 && fstatfs(fd, &filesystem) == 0 &&
         filesystem.f_type == PROC_SUPER_MAGIC;
}
bool PidfdInfo(const LaunchedProcess& child, std::string* error) {
  Fd info{
      open(("/proc/self/fdinfo/" + std::to_string(child.descriptor)).c_str(),
           O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
  if (!Procfs(info.value)) {
    if (error) *error = "cannot inspect genuine pidfd metadata";
    return false;
  }
  std::string text;
  char bytes[4096];
  for (;;) {
    const auto size = read(info.value, bytes, sizeof(bytes));
    if (size < 0 && errno == EINTR) continue;
    if (size < 0 ||
        (size > 0 && static_cast<std::size_t>(size) > 65536 - text.size())) {
      if (error) *error = "cannot read bounded pidfd metadata";
      return false;
    }
    if (!size) break;
    text.append(bytes, static_cast<std::size_t>(size));
  }
  return ValidateLinuxPidfdIdentity(text, child.pid, error);
}
}  // namespace
#endif
bool HasLoopbackUdpBinding(const std::vector<UdpBinding>& bindings,
                           const std::string& address, std::uint16_t port) {
  if (!port || (address != "127.0.0.1" && address != "::1")) return false;
  const char* wildcard = address == "::1" ? "::" : "0.0.0.0";
  for (const auto& binding : bindings)
    if (binding.port == port &&
        (binding.address == address || binding.address == wildcard))
      return true;
  return false;
}
bool ReadOwnedUdpBindings(const LaunchedProcess& child,
                          std::vector<UdpBinding>* bindings,
                          std::string* error) {
  if (error) error->clear();
  auto fail = [&](const char* message) {
    if (error) *error = message;
    return false;
  };
  if (!bindings) return fail("missing UDP binding output");
  bindings->clear();
  if (child.descriptor < 0 || child.pid <= 0)
    return fail("invalid UDP owner child");
#if defined(__linux__) && defined(SYS_pidfd_getfd)
  if (!PidfdInfo(child, error)) return false;
  bool alive = false;
  if (!ProcessDescriptorAlive(child.descriptor, &alive, error)) return false;
  if (!alive) return fail("UDP owner child has exited");
  Fd directory_fd{open(("/proc/" + std::to_string(child.pid) + "/fd").c_str(),
                       O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW)};
  if (!Procfs(directory_fd.value))
    return fail("cannot inspect genuine process descriptor directory");
  // fdopendir takes ownership only on success. Keep CLOEXEC throughout.
  Directory directory{fdopendir(directory_fd.value)};
  if (!directory.value) return fail("cannot enumerate process descriptors");
  directory_fd.value = -1;
  std::vector<UdpBinding> result;
  std::size_t descriptors = 0;
  for (;;) {
    errno = 0;
    const auto* entry = readdir(directory.value);
    if (!entry) {
      if (errno) return fail("cannot complete process descriptor enumeration");
      break;
    }
    const std::string_view name(entry->d_name);
    if (name == "." || name == "..") continue;
    if (++descriptors > 4096)
      return fail("UDP owner descriptor snapshot exceeds bounds");
    int number = -1;
    const auto parsed =
        std::from_chars(name.data(), name.data() + name.size(), number);
    if (parsed.ec != std::errc{} || parsed.ptr != name.data() + name.size() ||
        number < 0)
      return fail("invalid process descriptor entry");
    // Duplicate from the retained process, not by opening /proc/PID/fd/N links.
    // Permission denial or descriptor churn is an error, never an empty
    // success.
    Fd socket{static_cast<int>(
        syscall(SYS_pidfd_getfd, child.descriptor, number, 0))};
    if (socket.value < 0) {
      if (errno == EPERM || errno == EACCES)
        return fail("permission denied inspecting pinned process descriptors");
      if (errno == ENOSYS)
        return fail("native UDP inspection requires pidfd_getfd support");
      if (errno == EBADF)
        return fail("UDP owner descriptor changed during inspection");
      return fail("cannot duplicate pinned process descriptor");
    }
    int type = 0;
    socklen_t size = sizeof(type);
    if (getsockopt(socket.value, SOL_SOCKET, SO_TYPE, &type, &size) != 0) {
      if (errno == ENOTSOCK) continue;
      return fail("cannot inspect duplicated descriptor type");
    }
    if (size != sizeof(type)) return fail("invalid duplicated socket type");
    if (type != SOCK_DGRAM) continue;
    int domain = 0;
    size = sizeof(domain);
    if (getsockopt(socket.value, SOL_SOCKET, SO_DOMAIN, &domain, &size) != 0 ||
        size != sizeof(domain))
      return fail("cannot inspect duplicated socket domain");
    if (domain != AF_INET && domain != AF_INET6) continue;
    int protocol = 0;
    size = sizeof(protocol);
    if (getsockopt(socket.value, SOL_SOCKET, SO_PROTOCOL, &protocol, &size) !=
            0 ||
        size != sizeof(protocol))
      return fail("cannot inspect duplicated socket protocol");
    if (protocol != IPPROTO_UDP) continue;
    sockaddr_storage storage{};
    size = sizeof(storage);
    if (getsockname(socket.value, reinterpret_cast<sockaddr*>(&storage),
                    &size) != 0)
      return fail("cannot inspect duplicated UDP binding");
    char address[INET6_ADDRSTRLEN]{};
    std::uint16_t port = 0;
    if (domain == AF_INET && storage.ss_family == AF_INET &&
        size == sizeof(sockaddr_in)) {
      sockaddr_in local{};
      std::memcpy(&local, &storage, sizeof(local));
      if (!inet_ntop(AF_INET, &local.sin_addr, address, sizeof(address)))
        return fail("invalid IPv4 UDP owner address");
      port = ntohs(local.sin_port);
    } else if (domain == AF_INET6 && storage.ss_family == AF_INET6 &&
               size == sizeof(sockaddr_in6)) {
      sockaddr_in6 local{};
      std::memcpy(&local, &storage, sizeof(local));
      if (!inet_ntop(AF_INET6, &local.sin6_addr, address, sizeof(address)))
        return fail("invalid IPv6 UDP owner address");
      port = ntohs(local.sin6_port);
    } else
      return fail("invalid UDP owner address family or length");
    if (port) result.push_back({address, port});
  }
  if (!ProcessDescriptorAlive(child.descriptor, &alive, error)) return false;
  if (!alive) return fail("UDP owner exited during descriptor inspection");
  *bindings = std::move(result);
  return true;
#elif defined(__FreeBSD__)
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
      bytes.resize(size);
      fetched = true;
      break;
    }
    if (errno != ENOMEM)
      return fail("cannot read UDP owner descriptor snapshot");
  }
  if (!fetched) return fail("UDP owner descriptor snapshot kept growing");
  std::vector<UdpBinding> result;
  for (std::size_t offset = 0; offset < bytes.size();) {
    int size = 0;
    if (bytes.size() - offset < sizeof(size))
      return fail("truncated UDP owner record");
    std::memcpy(&size, bytes.data() + offset, sizeof(size));
    if (size <= 0 ||
        static_cast<std::size_t>(size) < offsetof(kinfo_file, kf_path) + 1 ||
        static_cast<std::size_t>(size) > sizeof(kinfo_file) ||
        static_cast<std::size_t>(size) > bytes.size() - offset)
      return fail("invalid UDP owner descriptor record");
    kinfo_file file{};
    std::memcpy(&file, bytes.data() + offset, static_cast<std::size_t>(size));
    offset += static_cast<std::size_t>(size);
    if (file.kf_type != KF_TYPE_SOCKET || file.kf_fd < 0 ||
        file.kf_sock_type != SOCK_DGRAM || file.kf_sock_protocol != IPPROTO_UDP)
      continue;
    char address[INET6_ADDRSTRLEN]{};
    std::uint16_t port = 0;
    if (file.kf_sock_domain == AF_INET &&
        file.kf_sa_local.ss_family == AF_INET) {
      sockaddr_in local{};
      std::memcpy(&local, &file.kf_sa_local, sizeof(local));
      if (!inet_ntop(AF_INET, &local.sin_addr, address, sizeof(address)))
        return fail("invalid IPv4 UDP owner address");
      port = ntohs(local.sin_port);
    } else if (file.kf_sock_domain == AF_INET6 &&
               file.kf_sa_local.ss_family == AF_INET6) {
      sockaddr_in6 local{};
      std::memcpy(&local, &file.kf_sa_local, sizeof(local));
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
  return fail(
      "native UDP owner inspection is unavailable on this platform/kernel");
#endif
}
}  // namespace dang::native
