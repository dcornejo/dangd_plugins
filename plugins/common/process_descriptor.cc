// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Pinned native process signaling and bounded exit acknowledgement. */
#include "plugins/common/process_descriptor.h"
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#if defined(__linux__)
#include <sys/syscall.h>
#include <unistd.h>
#elif defined(__FreeBSD__)
#include <sys/procdesc.h>
#endif
#include <cerrno>
#include <cstring>
#include <charconv>
namespace dang::native {
namespace {
bool Fail(const char* text, std::string* error) {
  if (error) *error = text;
  return false;
}
bool SystemError(const char* operation, std::string* error) {
  if (error) *error = std::string(operation) + ": " + std::strerror(errno);
  return false;
}
int Signal(int fd, int signal) {
  struct stat state{};
  if (fstat(fd, &state) < 0) return -1;
  // Linux also accepts /proc/<pid> directory fds for pidfd_send_signal, but
  // those directories have ordinary readability rather than pidfd exit
  // events. Reject them before either observation or any mutating signal.
  if (S_ISDIR(state.st_mode)) {
    errno = EINVAL;
    return -1;
  }
#if defined(__linux__) && defined(SYS_pidfd_send_signal)
  return static_cast<int>(syscall(SYS_pidfd_send_signal, fd, signal, nullptr, 0));
#elif defined(__FreeBSD__)
  return pdkill(fd, signal);
#else
  (void)fd;
  (void)signal;
  errno = ENOTSUP;
  return -1;
#endif
}
bool ValidTimeout(std::chrono::milliseconds timeout, std::string* error) {
  return (timeout.count() >= 0 && timeout <= std::chrono::seconds(30)) ||
         Fail("process exit timeout must be between 0 and 30000 ms", error);
}
}  // namespace
bool ValidateLinuxPidfdIdentity(std::string_view snapshot, pid_t expected,
    std::string* error) {
  if (error) error->clear();
  if (expected <= 0 || snapshot.empty() || snapshot.size() > 65536 ||
      snapshot.find('\0') != std::string_view::npos)
    return Fail("invalid pidfd identity snapshot or expected PID", error);
  bool found = false;
  while (!snapshot.empty()) {
    const auto end = snapshot.find('\n');
    auto line = snapshot.substr(0, end);
    if (line.starts_with("Pid:")) {
      if (found) return Fail("duplicate pidfd identity record", error);
      found = true; line.remove_prefix(4);
      const auto first = line.find_first_not_of(" \t");
      if (first == std::string_view::npos) return Fail("missing pidfd PID value", error);
      line.remove_prefix(first);
      line = line.substr(0, line.find_last_not_of(" \t") + 1);
      pid_t value = -1;
      const auto parsed = std::from_chars(line.data(), line.data() + line.size(), value);
      if (parsed.ec != std::errc{} || parsed.ptr != line.data() + line.size() ||
          value <= 0 || value != expected)
        return Fail("pidfd identity does not match the expected PID", error);
    }
    if (end == std::string_view::npos) break;
    snapshot.remove_prefix(end + 1);
  }
  return found || Fail("missing pidfd identity record", error);
}
bool ProcessDescriptorAlive(int fd, bool* alive, std::string* error) {
  if (!alive) return Fail("missing process-state output", error);
  *alive = false;
  if (fd < 0) return Fail("invalid process descriptor", error);
  // Signal zero verifies native descriptor type and signal authority without
  // changing state. A regular fd must not be mistaken for an exited process
  // merely because poll() says it is readable (e.g. /dev/null or a pipe).
  if (Signal(fd, 0) < 0) {
    if (errno == ESRCH) return true;
    return SystemError("probe native process descriptor", error);
  }
  pollfd state{.fd = fd, .events = POLLIN, .revents = 0};
  const int result = poll(&state, 1, 0);
  if (result < 0) return SystemError("observe native process descriptor", error);
  if (state.revents & (POLLERR | POLLNVAL))
    return Fail("native process descriptor has an observation error", error);
  if (result == 0) {
    *alive = true;
    return true;
  }
  // Linux pidfds report POLLIN on exit; FreeBSD procdescs report POLLHUP.
  if (state.revents & (POLLIN | POLLHUP)) return true;
  return Fail("unexpected native process descriptor event", error);
}
bool SignalProcessDescriptor(int fd, ProcessSignal signal, std::string* error) {
  if (fd < 0) return Fail("invalid process descriptor", error);
  if (signal != ProcessSignal::kTerminate && signal != ProcessSignal::kKill)
    return Fail("unsupported process signal", error);
  if (Signal(fd, signal == ProcessSignal::kTerminate ? SIGTERM : SIGKILL) == 0 ||
      errno == ESRCH)
    return true;
  return SystemError("signal native process descriptor", error);
}
bool WaitForProcessDescriptorExit(int fd, std::chrono::milliseconds timeout,
                                  std::string* error) {
  if (!ValidTimeout(timeout, error)) return false;
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  for (;;) {
    bool alive = false;
    if (!ProcessDescriptorAlive(fd, &alive, error)) return false;
    if (!alive) return true;
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline)
      return Fail("process exit was not acknowledged within deadline", error);
    const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - now);
    pollfd state{.fd = fd, .events = POLLIN, .revents = 0};
    const int result = poll(&state, 1, static_cast<int>(remaining.count()));
    if (result < 0 && errno != EINTR)
      return SystemError("wait for native process exit", error);
    // Recheck native identity/state even after an event or interruption. Never
    // translate an unexpected event into an acknowledged service stop.
  }
}
bool StopProcessDescriptor(int fd, std::chrono::milliseconds timeout,
                           std::string* error) {
  // Reject invalid deadlines before any signal can change process state.
  return ValidTimeout(timeout, error) &&
         SignalProcessDescriptor(fd, ProcessSignal::kTerminate, error) &&
         WaitForProcessDescriptorExit(fd, timeout, error);
}
}  // namespace dang::native
