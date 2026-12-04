// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Native cgroup object continuity without controller/process mutation.
 */
#include "plugins/common/cgroup_identity.h"

#include "plugins/common/process_cgroup.h"
#if defined(__linux__)
#include <fcntl.h>
#include <linux/magic.h>
#include <linux/nsfs.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

#include <utility>
#endif
namespace dang::native {
namespace {
bool Fail(const char* text, std::string* error) {
  if (error) *error = text;
  return false;
}
#if defined(__linux__)
constexpr const char* root_path = "/sys/fs/cgroup";
constexpr const char* namespace_path = "/proc/thread-self/ns/cgroup";
constexpr int directory_flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;
struct Fd {
  explicit Fd(int fd) : value(fd) {}
  Fd(const Fd&) = delete;
  Fd& operator=(const Fd&) = delete;
  ~Fd() {
    if (value >= 0) close(value);
  }
  int Release() { return std::exchange(value, -1); }
  int value;
};
bool CgroupDirectory(int fd) {
  struct stat info{};
  struct statfs filesystem{};
  return fd >= 0 && fstat(fd, &info) == 0 && S_ISDIR(info.st_mode) &&
         fstatfs(fd, &filesystem) == 0 &&
         filesystem.f_type == CGROUP2_SUPER_MAGIC;
}
bool Same(int first, int second) {
  struct stat a{}, b{};
  return first >= 0 && second >= 0 && fstat(first, &a) == 0 &&
         fstat(second, &b) == 0 && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}
int OpenBelow(int root, const std::string& path) {
  // Validation precedes this walk. Every component is opened relative to the
  // preceding retained directory, never via a path containing a symlink/.. .
  Fd current{fcntl(root, F_DUPFD_CLOEXEC, 0)};
  if (current.value < 0) return -1;
  for (std::size_t offset = 1; offset < path.size();) {
    const auto end = path.find('/', offset);
    const auto part =
        path.substr(offset, end == std::string::npos ? end : end - offset);
    const int next = openat(current.value, part.c_str(), directory_flags);
    close(current.value);
    current.value = next;
    if (!CgroupDirectory(current.value)) return -1;
    if (end == std::string::npos) break;
    offset = end + 1;
  }
  return current.Release();
}
class Identity final : public CgroupIdentity {
 public:
  explicit Identity(std::string path)
      : path_(std::move(path)),
        namespace_{open(namespace_path, O_RDONLY | O_CLOEXEC)},
        root_{open(root_path, directory_flags)},
        leaf_{CgroupDirectory(root_.value) ? OpenBelow(root_.value, path_)
                                           : -1} {}
  bool Verify(std::string* error) override {
    if (error) error->clear();
    Fd current_namespace{open(namespace_path, O_RDONLY | O_CLOEXEC)};
    if (namespace_.value < 0 || current_namespace.value < 0 ||
        ioctl(namespace_.value, NS_GET_NSTYPE) != CLONE_NEWCGROUP ||
        ioctl(current_namespace.value, NS_GET_NSTYPE) != CLONE_NEWCGROUP ||
        !Same(namespace_.value, current_namespace.value))
      return Fail("reader cgroup namespace changed or cannot be inspected",
                  error);
    Fd current_root{open(root_path, directory_flags)};
    if (!CgroupDirectory(root_.value) || !CgroupDirectory(current_root.value) ||
        !Same(root_.value, current_root.value))
      return Fail("cgroup filesystem root changed or is unavailable", error);
    Fd current_leaf{OpenBelow(root_.value, path_)};
    if (!CgroupDirectory(leaf_.value) || !CgroupDirectory(current_leaf.value) ||
        !Same(leaf_.value, current_leaf.value))
      return Fail("retained cgroup path changed or is unavailable", error);
    return true;
  }

 private:
  const std::string path_;
  Fd namespace_, root_, leaf_;
};
#endif
}  // namespace
std::unique_ptr<CgroupIdentity> PinLinuxUnifiedCgroup(const std::string& path,
                                                      std::string* error) {
  if (error) error->clear();
  if (!ValidUnifiedCgroupPath(path)) {
    Fail("invalid expected unified cgroup policy", error);
    return nullptr;
  }
#if defined(__linux__)
  auto identity = std::make_unique<Identity>(path);
  if (!identity->Verify(error)) return nullptr;
  return identity;
#else
  Fail("native cgroup identity requires Linux", error);
  return nullptr;
#endif
}
}  // namespace dang::native
