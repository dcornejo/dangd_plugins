// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Disposable child-owned IPv4/IPv6 loopback sockets; no clock/network setup.
 * Explicit root run supplies permission-sensitive native evidence. Default
 * unprivileged CTest runs refusal policy but skips socket fixtures.
 */
#include "plugins/common/udp_owner.h"
#include "plugins/common/process_descriptor.h"
#include "plugins/common/process_release.h"
#include <gtest/gtest.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#include <sys/prctl.h>
#include <linux/capability.h>
#else
#include <sys/param.h>
#include <sys/procdesc.h>
#endif
#include <cerrno>
#include <chrono>
namespace dang::native {
namespace {
using namespace std::chrono_literals;
struct Ports { std::uint16_t ipv4 = 0, ipv6 = 0; };
/** Child owns stable descriptors until pipe EOF; parent never reads or writes
 * their socket data. PD_DAEMON prevents procdesc close from implicitly killing.
 */
struct Child {
  LaunchedProcess process;
  int release[2]{-1, -1}, ready[2]{-1, -1};
  Ports ports;
  bool started = false;
  explicit Child(bool nondumpable = false) {
#if !defined(__linux__)
    (void)nondumpable;
#endif
    if (pipe2(release, O_CLOEXEC) != 0 || pipe2(ready, O_CLOEXEC) != 0) return;
#if defined(__linux__)
    process.pid = fork();
#else
    process.pid = pdfork(&process.descriptor, PD_DAEMON | PD_CLOEXEC);
#endif
    if (process.pid == 0) {
      close(release[1]); close(ready[0]);
#if defined(__linux__)
      if (nondumpable && prctl(PR_SET_DUMPABLE, 0) != 0) _exit(5);
#endif
      const int ipv4 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
      const int ipv6 = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
      sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
      sockaddr_in6 b{}; b.sin6_family = AF_INET6; b.sin6_addr = in6addr_loopback;
#if defined(__FreeBSD__)
      a.sin_len = sizeof(a); b.sin6_len = sizeof(b);
#endif
      if (ipv4 < 0 || ipv6 < 0 || bind(ipv4, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0 ||
          bind(ipv6, reinterpret_cast<sockaddr*>(&b), sizeof(b)) != 0) _exit(2);
      socklen_t size = sizeof(a);
      if (getsockname(ipv4, reinterpret_cast<sockaddr*>(&a), &size) != 0) _exit(3);
      size = sizeof(b);
      if (getsockname(ipv6, reinterpret_cast<sockaddr*>(&b), &size) != 0) _exit(3);
      const Ports bound{ntohs(a.sin_port), ntohs(b.sin6_port)};
      if (write(ready[1], &bound, sizeof(bound)) != sizeof(bound)) _exit(4);
      // Keep ready[1] open too: the inspected fd table stays stable after the
      // handshake, avoiding a test-generated close/getfd race.
      char byte;
      while (read(release[0], &byte, 1) < 0 && errno == EINTR) {}
      _exit(0);
    }
    close(release[0]); release[0] = -1;
    close(ready[1]); ready[1] = -1;
    if (process.pid < 0) return;
#if defined(__linux__)
    process.descriptor = static_cast<int>(syscall(SYS_pidfd_open, process.pid, 0));
#endif
    ssize_t count;
    do { count = read(ready[0], &ports, sizeof(ports)); } while (count < 0 && errno == EINTR);
    started = count == sizeof(ports) && ports.ipv4 && ports.ipv6 && process.descriptor >= 0;
  }
  void Exit() { if (release[1] >= 0) { close(release[1]); release[1] = -1; } }
  ~Child() {
    Exit();
    for (const int fd : {release[0], ready[0], ready[1]}) if (fd >= 0) close(fd);
    if (process.descriptor >= 0) {
      std::string error;
      if (!WaitForProcessDescriptorExit(process.descriptor, 3s, &error)) {
        // Explicit force cleanup targets only this fixture's retained child.
        EXPECT_TRUE(SignalProcessDescriptor(process.descriptor, ProcessSignal::kKill, &error));
        EXPECT_TRUE(WaitForProcessDescriptorExit(process.descriptor, 3s, &error)) << error;
      }
      EXPECT_TRUE(ReleaseExitedProcess(&process, &error)) << error;
    } else if (process.pid > 0) {
      // Capture failed: EOF still releases this unreaped fixture child.
      while (waitpid(process.pid, nullptr, 0) < 0 && errno == EINTR) {}
    }
  }
};
TEST(UdpOwnerNative, InvalidReferenceClearsOutputWithoutAffectingBorrowedDescriptor) {
  const int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
  ASSERT_GE(fd, 0);
  std::string error; std::vector<UdpBinding> bindings{{"127.0.0.1", 123}};
  EXPECT_FALSE(ReadOwnedUdpBindings({fd, getpid()}, &bindings, &error));
  EXPECT_TRUE(bindings.empty()); EXPECT_GE(fcntl(fd, F_GETFD), 0);
  close(fd);
}
TEST(UdpOwnerNative, ExactPinnedChildOwnsBothLoopbackFamiliesAndRemainsAlive) {
  if (geteuid() != 0) GTEST_SKIP() << "explicit root-only socket-inspection fixture";
  Child child; ASSERT_TRUE(child.started);
  std::string error; std::vector<UdpBinding> bindings;
  ASSERT_TRUE(ReadOwnedUdpBindings(child.process, &bindings, &error)) << error;
  EXPECT_TRUE(HasLoopbackUdpBinding(bindings, "127.0.0.1", child.ports.ipv4));
  EXPECT_TRUE(HasLoopbackUdpBinding(bindings, "::1", child.ports.ipv6));
  const auto wrong = static_cast<std::uint16_t>(child.ports.ipv4 == 65535 ? 1 : child.ports.ipv4 + 1);
  EXPECT_FALSE(HasLoopbackUdpBinding(bindings, "127.0.0.1", wrong));
  bool alive = false;
  EXPECT_TRUE(ProcessDescriptorAlive(child.process.descriptor, &alive, &error)); EXPECT_TRUE(alive);
  ASSERT_TRUE(ReadOwnedUdpBindings(child.process, &bindings, &error)) << error;
  EXPECT_TRUE(HasLoopbackUdpBinding(bindings, "127.0.0.1", child.ports.ipv4));
}
TEST(UdpOwnerNative, ForgedPidRefusesAndDoesNotCloseOrStopTheActualChild) {
  if (geteuid() != 0) GTEST_SKIP() << "explicit root-only socket-inspection fixture";
  Child child; ASSERT_TRUE(child.started);
  auto forged = child.process; forged.pid = getpid();
  std::string error; std::vector<UdpBinding> bindings{{"127.0.0.1", 123}};
  EXPECT_FALSE(ReadOwnedUdpBindings(forged, &bindings, &error)); EXPECT_TRUE(bindings.empty());
  ASSERT_TRUE(ReadOwnedUdpBindings(child.process, &bindings, &error)) << error;
  EXPECT_TRUE(HasLoopbackUdpBinding(bindings, "127.0.0.1", child.ports.ipv4));
}
TEST(UdpOwnerNative, ExitedPinnedChildNeverPublishesStaleBindings) {
  if (geteuid() != 0) GTEST_SKIP() << "explicit root-only socket-inspection fixture";
  Child child; ASSERT_TRUE(child.started);
  std::string error;
  child.Exit();
  ASSERT_TRUE(WaitForProcessDescriptorExit(child.process.descriptor, 3s, &error)) << error;
  std::vector<UdpBinding> bindings{{"127.0.0.1", child.ports.ipv4}};
  EXPECT_FALSE(ReadOwnedUdpBindings(child.process, &bindings, &error)); EXPECT_TRUE(bindings.empty());
}
#if defined(__linux__)
TEST(UdpOwnerNative, PermissionRestrictedInspectorRefusesRatherThanReportingNoSockets) {
  if (geteuid() != 0) GTEST_SKIP() << "explicit root-only capability-drop fixture";
  Child child(true); ASSERT_TRUE(child.started);
  std::string error; std::vector<UdpBinding> bindings;
  ASSERT_TRUE(ReadOwnedUdpBindings(child.process, &bindings, &error)) << error;
  const pid_t inspector = fork();
  ASSERT_GE(inspector, 0);
  if (inspector == 0) {
    // Drop only this disposable observer's capabilities. Do not alter any
    // account, ptrace sysctl, normal service or the parent test process.
    __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3, 0};
    __user_cap_data_struct capabilities[2]{};
    if (syscall(SYS_capset, &header, capabilities) != 0) _exit(2);
    std::vector<UdpBinding> stale{{"127.0.0.1", 123}};
    const bool refused = !ReadOwnedUdpBindings(child.process, &stale, &error);
    _exit(refused && stale.empty() && !error.empty() ? 0 : 1);
  }
  int status = 0; pid_t observed;
  do { observed = waitpid(inspector, &status, 0); } while (observed < 0 && errno == EINTR);
  ASSERT_EQ(observed, inspector); ASSERT_TRUE(WIFEXITED(status)); EXPECT_EQ(WEXITSTATUS(status), 0);
  ASSERT_TRUE(ReadOwnedUdpBindings(child.process, &bindings, &error)) << error;
  EXPECT_TRUE(HasLoopbackUdpBinding(bindings, "127.0.0.1", child.ports.ipv4));
}
#endif
}
}
