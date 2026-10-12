// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Validate deployment authority without daemon/service mutations. */
#include "plugins/ntp/src/freebsd/ntpd_deployment.h"
#include "plugins/common/trusted_path.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <utility>
namespace dang::ntp {
namespace {
bool Fail(const char* text, std::string* error) {
  if (error) *error = text;
  return false;
}
bool OptionalFile(int directory, const char* name, uid_t owner, std::string* error) {
  const int fd = openat(directory, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0) return errno == ENOENT || Fail("cannot securely open ntpd deployment file", error);
  struct stat state{};
  const bool safe = fstat(fd, &state) == 0 && S_ISREG(state.st_mode) &&
      state.st_nlink == 1 && state.st_uid == owner && !(state.st_mode & 07022);
  close(fd);
  return safe || Fail("ntpd deployment file has unsafe type, links, ownership or permissions", error);
}
}
NtpdDeployment::~NtpdDeployment() {
  if (executable >= 0) close(executable);
  if (directory >= 0) close(directory);
}
bool PrepareNtpdDeployment(const std::string& binary, const std::string& root,
    uid_t owner, bool temporary, NtpdDeployment* output, std::string* error) {
  if (error) error->clear();
  if (!output || output->executable != -1 || output->directory != -1 ||
      !output->arguments.empty() || !output->configuration.empty() || root == "/")
    return Fail("ntpd deployment requires empty output and dedicated root", error);
  NtpdDeployment prepared;
  prepared.directory = native::OpenTrustedDirectory(root, owner, temporary, error);
  if (prepared.directory < 0) return false;
  prepared.executable = native::OpenTrustedExecutable(binary, owner, temporary, error);
  if (prepared.executable < 0) return false;
  for (const auto* name : {"managed.conf", "ntpd.pid", "ntpd.drift"})
    if (!OptionalFile(prepared.directory, name, owner, error)) return false;
  prepared.configuration = root + "/managed.conf";
  prepared.arguments = {binary, "-n", "-c", prepared.configuration,
                        "-p", root + "/ntpd.pid", "-f", root + "/ntpd.drift"};
  output->arguments = std::move(prepared.arguments);
  output->configuration = std::move(prepared.configuration);
  output->directory = prepared.directory; prepared.directory = -1;
  output->executable = prepared.executable; prepared.executable = -1;
  return true;
}
}  // namespace dang::ntp
