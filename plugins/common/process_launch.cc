// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Pinned executable startup and bounded, secret-free exec handshake. */
#include "plugins/common/process_launch.h"
#include "plugins/common/process_descriptor.h"
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__linux__)
#include <linux/sched.h>
#include <sys/syscall.h>
#elif defined(__FreeBSD__)
#include <sys/param.h>
#include <sys/procdesc.h>
#include <sys/jail.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#endif
#include <cerrno>
#include <cstdint>
#include <climits>
#include <cstring>
namespace dang::native {
namespace {
bool Fail(const char* text, std::string* error) {
  if (error) *error = text;
  return false;
}
#if defined(__linux__) || defined(__FreeBSD__)
bool SystemError(const char* text, std::string* error, int code = errno) {
  if (error) *error = std::string(text) + ": " + std::strerror(code);
  return false;
}
struct Fd {
  int fd = -1;
  void Reset() { if (fd >= 0) close(fd); fd = -1; }
  ~Fd() { Reset(); }
};
#if defined(__FreeBSD__)
// Pure syscall with stack iovecs: usable after pdfork without allocator/locks.
int ClockJailPolicy(int authority, bool descriptor) {
#if defined(JAIL_GET_DESC) && defined(JAIL_USE_DESC)
  int adjust = -1, set = -1, returned = -1;
  char jid_key[] = "jid", desc_key[] = "desc";
  char adjust_key[] = "allow.adjtime", set_key[] = "allow.settime";
  iovec policy[] = {
    {descriptor ? static_cast<void*>(desc_key) : static_cast<void*>(jid_key), descriptor ? sizeof(desc_key) : sizeof(jid_key)},
    {&authority, sizeof(authority)},
    {adjust_key, sizeof(adjust_key)}, {&adjust, sizeof(adjust)},
    {set_key, sizeof(set_key)}, {&set, sizeof(set)},
    {desc_key, sizeof(desc_key)}, {&returned, sizeof(returned)}
  };
  // Do not include the duplicate desc output when checking a retained fd.
  if (syscall(SYS_jail_get, policy, descriptor ? 6U : 8U,
              descriptor ? JAIL_USE_DESC : JAIL_GET_DESC) < 0) return -1;
  if (adjust != 0 || set != 0) {
    if (!descriptor && returned >= 0) close(returned);
    errno = EPERM; return -1;
  }
  if (descriptor) return 0;
  const int pinned = fcntl(returned, F_DUPFD_CLOEXEC, 10);
  const int saved = errno;
  if (returned >= 0) close(returned);
  errno = saved;
  return pinned;
#else
  (void)authority; (void)descriptor;
  errno = ENOTSUP; return -1;
#endif
}
#endif
[[noreturn]] void ChildFailure(int fd, int code) {
  const char* bytes = reinterpret_cast<const char*>(&code);
  std::size_t sent = 0;
  while (sent < sizeof(code)) {
    const auto count = send(fd, bytes + sent, sizeof(code) - sent, MSG_NOSIGNAL);
    if (count < 0 && errno == EINTR) continue;
    if (count <= 0) break;
    sent += static_cast<std::size_t>(count);
  }
  _exit(127);
}
[[noreturn]] void ExecuteChild(int parent_socket, int executable, int report,
                              int null_stream, char* const* argv, int clock_jail) {
  // No allocation, locks or C++ destruction after fork. Prepare every pointer
  // in the parent; use only native async-signal-safe calls until exec/_exit.
  close(parent_socket);
  char gate = 0;
  ssize_t received;
  do { received = recv(report, &gate, 1, 0); } while (received < 0 && errno == EINTR);
  if (received != 1) _exit(126);
  // Parent prepared all source fds at >=10, avoiding dup2 source/destination
  // overlap even when the caller had closed one of its standard streams.
  if (dup2(executable, 3) < 0) ChildFailure(report, errno);
  if (dup2(report, 4) < 0) ChildFailure(report, errno);
  for (int fd = 0; fd < 3; ++fd)
    if (dup2(null_stream, fd) < 0) ChildFailure(4, errno);
  if (fcntl(3, F_SETFD, FD_CLOEXEC) < 0 ||
      fcntl(4, F_SETFD, FD_CLOEXEC) < 0) ChildFailure(4, errno);
#if defined(__FreeBSD__)
  if (clock_jail >= 0 && (dup2(clock_jail, 5) < 0 ||
      fcntl(5, F_SETFD, FD_CLOEXEC) < 0)) ChildFailure(4, errno);
#endif
#if defined(__linux__) && defined(SYS_close_range)
  if (syscall(SYS_close_range, 5U, UINT_MAX, 0U) < 0) ChildFailure(4, errno);
#elif defined(__FreeBSD__)
  if (close_range(clock_jail >= 0 ? 6U : 5U, UINT_MAX, 0) < 0) ChildFailure(4, errno);
#else
  ChildFailure(4, ENOTSUP);
#endif
  struct sigaction action{};
  action.sa_handler = SIG_DFL;
  sigemptyset(&action.sa_mask);
  for (int signal = 1; signal < NSIG; ++signal) {
    if (signal == SIGKILL || signal == SIGSTOP) continue;
    if (sigaction(signal, &action, nullptr) < 0 && errno != EINVAL)
      ChildFailure(4, errno);
  }
  sigset_t mask;
  sigemptyset(&mask);
  if (sigprocmask(SIG_SETMASK, &mask, nullptr) < 0 || chdir("/") < 0)
    ChildFailure(4, errno);
#if defined(__FreeBSD__)
#if defined(SYS_jail_attach_jd)
  if (clock_jail >= 0 &&
      (syscall(SYS_jail_attach_jd, 5) < 0 ||
       ClockJailPolicy(5, true) < 0 || chdir("/") < 0))
    ChildFailure(4, errno);
  if (clock_jail >= 0) close(5);
#else
  if (clock_jail >= 0) ChildFailure(4, ENOTSUP);
#endif
#else
  (void)clock_jail;
#endif
  char* environment[] = {nullptr};
#if defined(__linux__) && defined(SYS_execveat)
  syscall(SYS_execveat, 3, "", argv, environment, AT_EMPTY_PATH);
#elif defined(__FreeBSD__)
  fexecve(3, argv, environment);
#else
  errno = ENOTSUP;
#endif
  ChildFailure(4, errno);
}
#endif
}  // namespace
bool ValidateClockDeniedJail(int jail, std::string* error) {
  if (error) error->clear();
  if (jail <= 0) return Fail("clock-denied jail preflight requires a positive ID", error);
#if defined(__FreeBSD__)
  Fd authority;
  authority.fd = ClockJailPolicy(jail, false);
  return authority.fd >= 0 || SystemError("validate clock-denied jail", error);
#else
  return Fail("clock-denied jail preflight requires FreeBSD", error);
#endif
}
bool LaunchProcessDescriptor(int executable_fd,
                             const std::vector<std::string>& arguments,
                             std::chrono::milliseconds timeout,
                             LaunchedProcess* process, std::string* error,
                             int freebsd_clock_jail) {
  if (!process || process->descriptor != -1 || process->pid != -1)
    return Fail("launch requires an empty child output", error);
  if (timeout.count() <= 0 || timeout > std::chrono::seconds(30))
    return Fail("launch timeout must be between 1 and 30000 ms", error);
  if (freebsd_clock_jail < 0) return Fail("invalid clock-denied jail ID", error);
#if defined(__FreeBSD__)
  Fd clock_authority;
  if (freebsd_clock_jail != 0) {
    clock_authority.fd = ClockJailPolicy(freebsd_clock_jail, false);
    if (clock_authority.fd < 0) return SystemError("validate clock-denied jail", error);
  }
#else
  if (freebsd_clock_jail != 0)
    return Fail("clock-denied jail launch requires FreeBSD", error);
#endif
  if (arguments.empty() || arguments.size() > 64 || arguments[0].empty() ||
      arguments[0].front() != '/')
    return Fail("launch requires bounded absolute executable argv", error);
  std::size_t bytes = 0;
  for (const auto& argument : arguments) {
    if (argument.find('\0') != std::string::npos || argument.size() > 65536)
      return Fail("launch contains invalid argument bytes", error);
    bytes += argument.size() + 1;
    if (bytes > 65536) return Fail("launch argument vector exceeds 64 KiB", error);
  }
#if defined(__linux__) || defined(__FreeBSD__)
  struct stat state{};
  char magic[4];
  if (fstat(executable_fd, &state) < 0 || !S_ISREG(state.st_mode) ||
      !(state.st_mode & 0111) || (state.st_mode & 06000) ||
      pread(executable_fd, magic, sizeof(magic), 0) != static_cast<ssize_t>(sizeof(magic)) ||
      std::memcmp(magic, "\177ELF", sizeof(magic)) != 0)
    return Fail("launch requires a readable non-set-ID ELF executable", error);
  std::vector<char*> argv;
  argv.reserve(arguments.size() + 1);
  for (const auto& argument : arguments) argv.push_back(const_cast<char*>(argument.c_str()));
  argv.push_back(nullptr);
  Fd executable{fcntl(executable_fd, F_DUPFD_CLOEXEC, 10)};
  Fd null_original{open("/dev/null", O_RDWR | O_CLOEXEC)};
  Fd null_stream{null_original.fd < 0 ? -1 : fcntl(null_original.fd, F_DUPFD_CLOEXEC, 10)};
  int pair[2];
  if (executable.fd < 0 || null_stream.fd < 0 ||
      socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) < 0)
    return SystemError("prepare native launch descriptors", error);
  Fd parent{pair[0]}, child_socket{pair[1]};
  Fd report{fcntl(child_socket.fd, F_DUPFD_CLOEXEC, 10)};
  if (report.fd < 0) return SystemError("prepare launch handshake", error);
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  sigset_t blocked, previous;
  sigfillset(&blocked);
  const int block_error = pthread_sigmask(SIG_SETMASK, &blocked, &previous);
  if (block_error) return SystemError("block launch-thread signals", error, block_error);
#if defined(__FreeBSD__)
  process->pid = pdfork(&process->descriptor, PD_DAEMON | PD_CLOEXEC);
#elif defined(SYS_clone3)
  struct clone_args clone{};
  clone.flags = CLONE_PIDFD;
  clone.pidfd = reinterpret_cast<std::uintptr_t>(&process->descriptor);
  clone.exit_signal = SIGCHLD;
  process->pid = static_cast<pid_t>(syscall(SYS_clone3, &clone, sizeof(clone)));
#else
  errno = ENOTSUP;
  process->pid = -1;
#endif
  if (process->pid == 0)
    ExecuteChild(parent.fd, executable.fd, report.fd, null_stream.fd, argv.data(),
#if defined(__FreeBSD__)
                 clock_authority.fd
#else
                 -1
#endif
                 );
  const int create_error = errno;
  const int restore_error = pthread_sigmask(SIG_SETMASK, &previous, nullptr);
  if (restore_error) return SystemError("restore launch-thread signals", error, restore_error);
  if (process->pid < 0) return SystemError("create native child", error, create_error);
  child_socket.Reset();
  report.Reset();
  executable.Reset();
  null_stream.Reset();
  null_original.Reset();
  if (process->descriptor < 0)
    return Fail("native child creation did not return a pinned descriptor", error);
  if (std::chrono::steady_clock::now() >= deadline)
    return Fail("native launch acknowledgement timed out before execution", error);
  const char gate = 'x';
  if (send(parent.fd, &gate, 1, MSG_NOSIGNAL) != 1)
    return SystemError("release native child for execution", error);
  int launch_error = 0;
  std::size_t received = 0;
  for (;;) {
    if (std::chrono::steady_clock::now() >= deadline)
      return Fail("native launch acknowledgement timed out", error);
    const auto count = recv(parent.fd, reinterpret_cast<char*>(&launch_error) + received,
                            sizeof(launch_error) - received, MSG_DONTWAIT);
    if (count > 0) {
      received += static_cast<std::size_t>(count);
      if (received == sizeof(launch_error))
        return SystemError("native executable launch failed", error, launch_error);
      continue;
    }
    if (count == 0) {
      if (received) return Fail("incomplete native launch acknowledgement", error);
      bool alive = false;
      return ProcessDescriptorAlive(process->descriptor, &alive, error) &&
             (alive || Fail("launched process exited before observation", error));
    }
    if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
      return SystemError("read native launch acknowledgement", error);
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) return Fail("native launch acknowledgement timed out", error);
    const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - now);
    pollfd event{.fd = parent.fd, .events = POLLIN, .revents = 0};
    if (poll(&event, 1, static_cast<int>(remaining.count())) < 0 && errno != EINTR)
      return SystemError("wait for native launch acknowledgement", error);
    if (event.revents & (POLLERR | POLLNVAL))
      return Fail("native launch handshake observation failed", error);
  }
#else
  (void)executable_fd;
  return Fail("native executable launch is unavailable on this platform", error);
#endif
}
}  // namespace dang::native
