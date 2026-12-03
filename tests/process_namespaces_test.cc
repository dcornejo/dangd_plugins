// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Namespace snapshots; only fixture children change their own namespaces. */
#include "plugins/common/process_namespaces.h"
#include <gtest/gtest.h>
#include <fcntl.h>
#include <unistd.h>
#if defined(__linux__)
#include <cerrno>
#include <poll.h>
#include <sched.h>
#include <sys/wait.h>
#endif
namespace dang::native {
namespace {
struct Fd {
  int value;
  ~Fd() { if (value >= 0) close(value); }
};
TEST(ProcessNamespaces, InvalidAndOrdinaryDescriptorsRefuse) {
  std::string error = "stale";
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(-1, -1, &error));
  EXPECT_FALSE(error.empty()); EXPECT_NE(error, "stale");
  Fd ordinary{open("/dev/null", O_RDONLY | O_CLOEXEC)};
  ASSERT_GE(ordinary.value, 0);
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(ordinary.value, ordinary.value, &error));
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(ordinary.value, ordinary.value, nullptr));
  // Borrowed input must remain open even after refusal.
  EXPECT_GE(fcntl(ordinary.value, F_GETFD), 0);
}
#if defined(__linux__)
TEST(ProcessNamespaces, CurrentProcessMatchesAndClearsDiagnostic) {
  Fd process{open(("/proc/" + std::to_string(getpid())).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  Fd reference{open("/proc/thread-self", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  ASSERT_GE(process.value, 0); ASSERT_GE(reference.value, 0);
  std::string error = "stale";
  EXPECT_TRUE(ValidateLinuxProcessNamespaces(process.value, reference.value, &error)) << error;
  EXPECT_TRUE(error.empty());
  EXPECT_GE(fcntl(process.value, F_GETFD), 0);
  EXPECT_GE(fcntl(reference.value, F_GETFD), 0);
}
TEST(ProcessNamespaces, ProcRootAndNonProcDirectoryRefuse) {
  Fd process{open("/proc/thread-self", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  Fd root{open("/proc", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  Fd ordinary{open("/tmp", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  std::string error;
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(process.value, root.value, &error));
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(root.value, process.value, &error));
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(ordinary.value, process.value, &error));
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(process.value, ordinary.value, &error));
}
/** A child waits for pipe EOF, so every parent assertion/skip releases it.
 * PID isolation uses a grandchild: unshare alone changes pid_for_children,
 * whereas the actual grandchild becomes PID 1 only in its private namespace.
 * No shell, clock daemon, network interface, signal or host namespace change.
 */
struct Child {
  int release[2]{-1, -1}, ready[2]{-1, -1};
  pid_t child = -1, target = -1;
  explicit Child(int flags) {
    if (pipe2(release, O_CLOEXEC) != 0 || pipe2(ready, O_CLOEXEC) != 0) return;
    child = fork();
    if (child == 0) {
      close(release[1]); close(ready[0]);
      if (flags && unshare(flags) != 0) {
        const pid_t failure = -errno;
        (void)write(ready[1], &failure, sizeof(failure)); _exit(0);
      }
      pid_t grandchild = -1;
      if (flags == CLONE_NEWPID) {
        grandchild = fork();
        if (grandchild < 0) _exit(2);
        if (grandchild > 0) {
          (void)write(ready[1], &grandchild, sizeof(grandchild));
          close(ready[1]); close(release[0]);
          while (waitpid(grandchild, nullptr, 0) < 0 && errno == EINTR) {}
          _exit(0);
        }
      } else {
        const pid_t self = getpid();
        (void)write(ready[1], &self, sizeof(self));
      }
      close(ready[1]);
      char byte;
      while (read(release[0], &byte, 1) < 0 && errno == EINTR) {}
      _exit(0);
    }
    close(release[0]); release[0] = -1;
    close(ready[1]); ready[1] = -1;
    pollfd readable{.fd=ready[0], .events=POLLIN, .revents=0};
    if (child > 0 && poll(&readable, 1, 2000) > 0)
      if (read(ready[0], &target, sizeof(target)) != sizeof(target)) target = -1;
  }
  ~Child() {
    for (const int fd : {release[0], release[1], ready[0], ready[1]})
      if (fd >= 0) close(fd);
    if (child > 0) while (waitpid(child, nullptr, 0) < 0 && errno == EINTR) {}
  }
};
TEST(ProcessNamespaces, MatchingLiveChildPasses) {
  Child child(0); ASSERT_GT(child.target, 0);
  Fd process{open(("/proc/" + std::to_string(child.target)).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  Fd reference{open("/proc/thread-self", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  std::string error;
  EXPECT_TRUE(ValidateLinuxProcessNamespaces(process.value, reference.value, &error)) << error;
}
TEST(ProcessNamespaces, DifferentUserNamespaceRefuses) {
  Child child(CLONE_NEWUSER);
  if (child.target <= 0) GTEST_SKIP() << "kernel policy denies private user namespace fixture";
  Fd process{open(("/proc/" + std::to_string(child.target)).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  Fd reference{open("/proc/thread-self", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  std::string error;
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(process.value, reference.value, &error));
  EXPECT_EQ(error, "process user namespace differs or cannot be inspected");
}
TEST(ProcessNamespaces, DifferentActivePidNamespaceRefuses) {
  Child child(CLONE_NEWPID);
  if (child.target <= 0) GTEST_SKIP() << "kernel policy denies private PID namespace fixture";
  Fd process{open(("/proc/" + std::to_string(child.target)).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  Fd reference{open("/proc/thread-self", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  std::string error;
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(process.value, reference.value, &error));
  EXPECT_EQ(error, "process PID namespace differs or cannot be inspected");
}
#else
TEST(ProcessNamespaces, UnsupportedPlatformNeverClaimsAuthority) {
  Fd ordinary{open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
  std::string error;
  EXPECT_FALSE(ValidateLinuxProcessNamespaces(ordinary.value, ordinary.value, &error));
  EXPECT_EQ(error, "process namespace inspection requires Linux");
}
#endif
}
}
