// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Trusted inode locking without shell, polling, takeover or repair. */
#include "plugins/common/resource_lease.h"
#include "plugins/common/trusted_path.h"
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
namespace dang::native {
namespace {
struct Fd {
  int value = -1;
  ~Fd() { if (value >= 0) close(value); }
};
bool Fail(const char* message, std::string* error) { if (error) *error = message; return false; }
bool Private(const struct stat& state, uid_t owner) {
  return S_ISREG(state.st_mode) && state.st_uid == owner && state.st_nlink == 1 &&
      state.st_size == 0 && !(state.st_mode & 07077);
}
bool Same(const struct stat& a, const struct stat& b) {
  return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}
}
ResourceLease::ResourceLease(int directory_fd, int file_fd, std::string directory,
    std::string name, uid_t owner, bool temporary)
    : directory_fd_(directory_fd), file_fd_(file_fd), directory_(std::move(directory)),
      name_(std::move(name)), owner_(owner), temporary_(temporary) {}
ResourceLease::~ResourceLease() { close(file_fd_); close(directory_fd_); }
bool ResourceLease::Verify(std::string* error) const {
  if (error) error->clear();
  struct stat held{}, entry{}, original_directory{}, current_directory{};
  const int current = OpenTrustedDirectory(directory_, owner_, temporary_, error);
  if (current < 0) return false;
  const bool same_directory = fstat(directory_fd_, &original_directory) == 0 &&
      fstat(current, &current_directory) == 0 && Same(original_directory, current_directory);
  close(current);
  if (!same_directory || fstat(file_fd_, &held) != 0 ||
      fstatat(directory_fd_, name_.c_str(), &entry, AT_SYMLINK_NOFOLLOW) != 0 ||
      !Private(held, owner_) || !Private(entry, owner_) || !Same(held, entry))
    return Fail("resource lease path, inode or private-file policy changed", error);
  return true;
}
std::shared_ptr<ResourceLease> AcquireResourceLease(const std::string& directory,
    const std::string& name, uid_t owner, bool temporary, std::string* error) {
  if (error) error->clear();
  if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos ||
      name.find('\0') != std::string::npos) {
    Fail("resource lease requires a single non-symbolic filename", error); return nullptr;
  }
  Fd parent{OpenTrustedDirectory(directory, owner, temporary, error)};
  if (parent.value < 0) return nullptr;
  Fd file{openat(parent.value, name.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
  struct stat state{};
  if (file.value < 0 || fstat(file.value, &state) != 0 || !Private(state, owner) ||
      flock(file.value, LOCK_EX | LOCK_NB) != 0) {
    Fail("resource lease unavailable or file policy unsafe", error); return nullptr;
  }
  // Keep local descriptor guards through throwing string/object construction.
  // shared_ptr deletes the completed object if its control-block allocation fails.
  auto* retained = new ResourceLease(parent.value, file.value, directory, name, owner, temporary);
  parent.value = -1; file.value = -1;
  auto lease = std::shared_ptr<ResourceLease>(retained);
  if (!lease->Verify(error)) return nullptr;
  return lease;
}
}
