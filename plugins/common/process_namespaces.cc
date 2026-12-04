// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Descriptor-based namespace comparison and retention, never link text. */
#include "plugins/common/process_namespaces.h"
#if defined(__linux__)
#include <fcntl.h>
#include <linux/magic.h>
#include <linux/nsfs.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>
#endif
namespace dang::native {
namespace {
bool Fail(const char* message, std::string* error) {
  if (error) *error = message;
  return false;
}
#if defined(__linux__)
struct Fd {
  explicit Fd(int descriptor) : value(descriptor) {}
  Fd(const Fd&) = delete;
  Fd& operator=(const Fd&) = delete;
  int value;
  ~Fd() { if (value >= 0) close(value); }
};
bool ProcDirectory(int fd) {
  struct stat info{};
  struct statfs filesystem{};
  return fd >= 0 && fstat(fd, &info) == 0 && S_ISDIR(info.st_mode) &&
      fstatfs(fd, &filesystem) == 0 && filesystem.f_type == PROC_SUPER_MAGIC;
}
bool SameNamespace(int process, int reference, const char* name, int type) {
  // Intentionally follow only the kernel's namespace links beneath procfs.
  // NS_GET_NSTYPE additionally refuses ordinary files and wrong namespace kinds.
  Fd actual{openat(process, name, O_RDONLY | O_CLOEXEC)};
  Fd expected{openat(reference, name, O_RDONLY | O_CLOEXEC)};
  struct stat a{}, b{};
  return actual.value >= 0 && expected.value >= 0 &&
      ioctl(actual.value, NS_GET_NSTYPE) == type &&
      ioctl(expected.value, NS_GET_NSTYPE) == type &&
      fstat(actual.value, &a) == 0 && fstat(expected.value, &b) == 0 &&
      a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}
class NetworkIdentity final : public ProcessNetworkNamespaceIdentity {
 public:
  explicit NetworkIdentity(int descriptor) : retained_{descriptor} {}
  bool Verify(int process, std::string* error) override {
    if (error) error->clear();
    if (!ProcDirectory(process))
      return Fail("network namespace inspection requires a genuine procfs process directory", error);
    Fd current{openat(process, "ns/net", O_RDONLY | O_CLOEXEC)};
    struct stat actual{}, expected{};
    if (current.value < 0 || ioctl(current.value, NS_GET_NSTYPE) != CLONE_NEWNET ||
        ioctl(retained_.value, NS_GET_NSTYPE) != CLONE_NEWNET ||
        fstat(current.value, &actual) != 0 || fstat(retained_.value, &expected) != 0 ||
        actual.st_dev != expected.st_dev || actual.st_ino != expected.st_ino)
      return Fail("retained process network namespace changed or cannot be inspected", error);
    return true;
  }
 private:
  // Retaining the object prevents inode reuse while the baseline is in use.
  Fd retained_;
};
#endif
}
bool ValidateLinuxProcessNamespaces(int process, int reference, std::string* error) {
  if (error) error->clear();
#if defined(__linux__)
  if (!ProcDirectory(process) || !ProcDirectory(reference))
    return Fail("namespace inspection requires genuine procfs process directories", error);
  if (!SameNamespace(process, reference, "ns/user", CLONE_NEWUSER))
    return Fail("process user namespace differs or cannot be inspected", error);
  // pid, not pid_for_children: unshare(CLONE_NEWPID) alone changes only the
  // namespace for subsequent children, not the caller's active PID namespace.
  if (!SameNamespace(process, reference, "ns/pid", CLONE_NEWPID))
    return Fail("process PID namespace differs or cannot be inspected", error);
  return true;
#else
  (void)process; (void)reference;
  return Fail("process namespace inspection requires Linux", error);
#endif
}
std::unique_ptr<ProcessNetworkNamespaceIdentity> PinLinuxProcessNetworkNamespace(
    int process, std::string* error) {
  if (error) error->clear();
#if defined(__linux__)
  if (!ProcDirectory(process)) {
    Fail("network namespace inspection requires a genuine procfs process directory", error);
    return nullptr;
  }
  const int descriptor = openat(process, "ns/net", O_RDONLY | O_CLOEXEC);
  if (descriptor < 0 || ioctl(descriptor, NS_GET_NSTYPE) != CLONE_NEWNET) {
    if (descriptor >= 0) close(descriptor);
    Fail("cannot retain process network namespace", error);
    return nullptr;
  }
  auto identity = std::make_unique<NetworkIdentity>(descriptor);
  if (!identity->Verify(process, error)) return nullptr;
  return identity;
#else
  (void)process;
  Fail("process network namespace retention requires Linux", error);
  return nullptr;
#endif
}
}
