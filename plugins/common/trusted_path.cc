// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Walk trusted ancestors without following symlinks or path lookups. */
#include "plugins/common/trusted_path.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <filesystem>
namespace dang::native {
namespace {
int Fail(const char* message, std::string* error) {
  if (error) *error = message;
  return -1;
}
struct Fd { int fd; ~Fd() { if (fd >= 0) close(fd); } };
bool Normal(const std::string& path) {
  const std::filesystem::path parsed(path);
  return !path.empty() && path.find('\0') == std::string::npos &&
         parsed.is_absolute() && parsed.lexically_normal() == parsed;
}
int Directory(const std::string& path, uid_t owner, bool temporary,
               bool require_leaf_owner, std::string* error) {
  if (!Normal(path)) return Fail("trusted path must be absolute and normalized", error);
  Fd current{open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  if (current.fd < 0) return Fail("cannot open trusted path root", error);
  std::string prefix;
  for (const auto& part : std::filesystem::path(path).relative_path()) {
    prefix += "/" + part.string();
    Fd next{openat(current.fd, part.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW)};
    struct stat state{};
    if (next.fd < 0 || fstat(next.fd, &state) < 0 ||
        (state.st_uid != 0 && state.st_uid != owner))
      return Fail("trusted directory is missing, symbolic or has unsafe ownership", error);
    const bool sticky_ancestor = temporary && prefix != path && state.st_uid == 0 &&
        (state.st_mode & S_ISVTX) &&
        (prefix == "/tmp" || prefix == "/var/tmp" || prefix == "/private/tmp");
    if ((state.st_mode & 0022) && !sticky_ancestor)
      return Fail("trusted directory is writable by group or others", error);
    close(current.fd); current.fd = next.fd; next.fd = -1;
  }
  struct stat leaf{};
  if (fstat(current.fd, &leaf) < 0 || (leaf.st_mode & 0022) ||
      (require_leaf_owner && leaf.st_uid != owner))
    return Fail("trusted directory leaf has unexpected ownership", error);
  const int result = current.fd; current.fd = -1; return result;
}
}
int OpenTrustedDirectory(const std::string& path, uid_t owner, bool temporary,
                         std::string* error) {
  if (error) error->clear();
  return Directory(path, owner, temporary, true, error);
}
int OpenTrustedExecutable(const std::string& path, uid_t owner, bool temporary,
                          std::string* error) {
  if (error) error->clear();
  if (!Normal(path) || std::filesystem::path(path).filename().empty())
    return Fail("trusted executable path must be absolute and normalized", error);
  const auto parsed = std::filesystem::path(path);
  Fd directory{Directory(parsed.parent_path().string(), owner, temporary, false, error)};
  if (directory.fd < 0) return -1;
  Fd image{openat(directory.fd, parsed.filename().c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
  struct stat state{};
  if (image.fd < 0 || fstat(image.fd, &state) < 0 || !S_ISREG(state.st_mode) ||
      state.st_nlink != 1 || state.st_uid != owner || (state.st_mode & 07022) ||
      !(state.st_mode & 0100))
    return Fail("trusted executable has unsafe type, links, ownership or permissions", error);
  const int result = image.fd; image.fd = -1; return result;
}
}  // namespace dang::native
