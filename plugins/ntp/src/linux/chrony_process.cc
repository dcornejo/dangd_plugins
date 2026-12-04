// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Read-only, pidfd-pinned identity checks for the live chronyd process.
 */
#include "plugins/ntp/src/linux/chrony_process.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cerrno>
#include <utility>

#include "plugins/common/cgroup_identity.h"
#include "plugins/common/process_cgroup.h"
#include "plugins/common/process_namespaces.h"
namespace dang::ntp {
namespace {
struct Fd {
  explicit Fd(int value = -1) : fd(value) {}
  Fd(const Fd&) = delete;
  Fd& operator=(const Fd&) = delete;
  int fd;
  ~Fd() {
    if (fd >= 0) close(fd);
  }
};
bool Fail(const char* text, std::string* error) {
  if (error) *error = text;
  return false;
}
bool Read(int directory, const char* name, std::string* contents) {
  Fd file{openat(directory, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
  if (file.fd < 0) return false;
  char buffer[4096];
  for (;;) {
    const auto count = read(file.fd, buffer, sizeof(buffer));
    if (count < 0 && errno == EINTR) continue;
    if (count < 0) return false;
    if (count == 0) return true;
    contents->append(buffer, static_cast<std::size_t>(count));
    if (contents->size() > 65536) return false;
  }
}
class Identity final : public native::ProcessIdentity {
 public:
  Identity(std::uint32_t pid, const std::string& executable,
           const std::vector<std::string>& arguments,
           const native::ProcessCredentialPolicy& credentials,
           const std::string& cgroup,
           std::unique_ptr<native::CgroupIdentity> cgroup_identity)
      : pid_(pid),
        executable_(executable),
        arguments_(arguments),
        credentials_(credentials),
        cgroup_(cgroup),
        process_{static_cast<int>(syscall(SYS_pidfd_open, pid, 0))},
        directory_{open(("/proc/" + std::to_string(pid)).c_str(),
                        O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW)},
        expected_{open(executable.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW)},
        cgroup_identity_(std::move(cgroup_identity)) {}
  bool RetainNetwork(std::string* error) {
    if (network_identity_) return Fail("chrony network namespace already retained", error);
    if (!Alive(error)) return false;
    network_identity_ = native::PinLinuxProcessNetworkNamespace(directory_.fd, error);
    return network_identity_ && Alive(error);
  }
  bool Verify(std::uint32_t pid, const std::string& cgroup,
              std::string* error) override {
    if (error) error->clear();
    if (pid != pid_ || cgroup != cgroup_)
      return Fail("retained chrony process metadata changed", error);
    if (!Alive(error)) return false;
    if (!cgroup_identity_->Verify(error)) return false;
    if (!Network(error)) return false;
    // The procfs exe link is intentionally followed, unlike configured paths.
    Fd actual{openat(directory_.fd, "exe", O_RDONLY | O_CLOEXEC)};
    Fd named{open(executable_.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
    struct stat a{}, b{}, c{};
    if (actual.fd < 0 || named.fd < 0 || fstat(actual.fd, &a) < 0 ||
        fstat(expected_.fd, &b) < 0 || fstat(named.fd, &c) < 0 ||
        a.st_dev != b.st_dev || a.st_ino != b.st_ino || c.st_dev != b.st_dev ||
        c.st_ino != b.st_ino)
      return Fail("chrony running executable does not match the trusted binary",
                  error);
    std::string command, status;
    if (!Read(directory_.fd, "cmdline", &command) ||
        !Read(directory_.fd, "status", &status) || command.empty() ||
        command.back() != '\0')
      return Fail("cannot read stable chrony process identity", error);
    std::vector<std::string> observed;
    std::size_t start = 0;
    for (std::size_t end = 0; end < command.size(); ++end)
      if (command[end] == '\0') {
        observed.push_back(command.substr(start, end - start));
        start = end + 1;
      }
    if (observed != arguments_)
      return Fail("chrony running argv does not match the dedicated invocation",
                  error);
    if (!native::ValidateLinuxProcCredentials(status, credentials_, error))
      return false;
    // This explicit profile shares the trusted inspector's user/PID namespaces.
    // Network namespace need not match that inspector (private isolation is
    // allowed); Network() instead compares it to the original retained object.
    Fd reference{open("/proc/thread-self", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
    if (!native::ValidateLinuxProcessNamespaces(directory_.fd, reference.fd,
                                                error))
      return false;
    std::string membership;
    if (!Read(directory_.fd, "cgroup", &membership))
      return Fail("cannot read process cgroup snapshot", error);
    if (!native::ValidateLinuxUnifiedCgroup(membership, cgroup_, error))
      return false;
    return Network(error) && cgroup_identity_->Verify(error) && Alive(error);
  }
  bool Exited(bool* exited, std::string* error) override {
    if (error) error->clear();
    if (!exited) return Fail("missing retained process exit output", error);
    *exited = false;
    if (process_.fd < 0)
      return Fail("missing retained process descriptor", error);
    pollfd state{.fd = process_.fd, .events = POLLIN, .revents = 0};
    const int result = poll(&state, 1, 0);
    if (result < 0 || (state.revents & (POLLERR | POLLNVAL)))
      return Fail("retained process exit observation failed", error);
    if (!result) return true;
    if (!(state.revents & (POLLIN | POLLHUP)))
      return Fail("unexpected retained process exit event", error);
    *exited = true;
    return true;
  }
  bool ReadUdpBindings(std::vector<native::UdpBinding>* bindings, std::string* error) override {
    if (error) error->clear();
    if (!bindings) return Fail("missing retained UDP binding output", error);
    bindings->clear();
    if (!Alive(error) || !cgroup_identity_->Verify(error) || !Network(error)) return false;
    std::vector<native::UdpBinding> observed;
    if (!native::ReadOwnedUdpBindings({process_.fd, static_cast<pid_t>(pid_)}, &observed, error) ||
        !Network(error) || !cgroup_identity_->Verify(error) || !Alive(error)) return false;
    *bindings = std::move(observed);
    return true;
  }

 private:
  bool Network(std::string* error) {
    if (!network_identity_) return Fail("chrony network namespace is not retained", error);
    return network_identity_->Verify(directory_.fd, error);
  }
  bool Alive(std::string* error) {
    if (process_.fd < 0 || directory_.fd < 0 || expected_.fd < 0)
      return Fail("cannot retain chrony process identity", error);
    bool exited = false;
    return Exited(&exited, error) &&
           (!exited ||
            Fail("retained chrony process exited or is unavailable", error));
  }
  const std::uint32_t pid_;
  const std::string executable_;
  const std::vector<std::string> arguments_;
  const native::ProcessCredentialPolicy credentials_;
  const std::string cgroup_;
  Fd process_, directory_, expected_;
  std::unique_ptr<native::CgroupIdentity> cgroup_identity_;
  std::unique_ptr<native::ProcessNetworkNamespaceIdentity> network_identity_;
};
}  // namespace
std::unique_ptr<native::ProcessIdentity> PinChronyProcess(
    std::uint32_t pid, const std::string& executable,
    const std::vector<std::string>& arguments,
    const native::ProcessCredentialPolicy& credentials,
    const std::string& expected_cgroup, std::string* error) {
  if (error) error->clear();
  if (!native::ValidUnifiedCgroupPath(expected_cgroup)) {
    Fail("invalid expected unified cgroup policy", error);
    return nullptr;
  }
  if (!pid) {
    Fail("chrony service has no live main process", error);
    return nullptr;
  }
  auto cgroup_identity = native::PinLinuxUnifiedCgroup(expected_cgroup, error);
  if (!cgroup_identity) return nullptr;
  auto identity =
      std::make_unique<Identity>(pid, executable, arguments, credentials,
                                 expected_cgroup, std::move(cgroup_identity));
  if (!identity->RetainNetwork(error) || !identity->Verify(pid, expected_cgroup, error)) return nullptr;
  return identity;
}
bool ValidateChronyProcess(std::uint32_t pid, const std::string& executable,
                           const std::vector<std::string>& arguments,
                           const native::ProcessCredentialPolicy& credentials,
                           const std::string& expected_cgroup,
                           std::string* error) {
  return PinChronyProcess(pid, executable, arguments, credentials,
                          expected_cgroup, error) != nullptr;
}
}  // namespace dang::ntp
