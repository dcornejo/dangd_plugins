// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Native pinned-process tests using disposable children, never ntpd. */
#include <gtest/gtest.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#elif defined(__FreeBSD__)
#include <sys/param.h>
#include <sys/procdesc.h>
#endif
#include <cerrno>
#include <chrono>
#include "plugins/common/process_descriptor.h"
namespace dang::native {
namespace {
using namespace std::chrono_literals;
class ProcessDescriptorTest : public testing::Test {
 protected:
  void Start(bool ignore_term = false) {
    int ready[2];
    ASSERT_EQ(pipe(ready), 0);
#if defined(__FreeBSD__)
    pid = pdfork(&fd, PD_DAEMON | PD_CLOEXEC);
#else
    pid = fork();
#endif
    ASSERT_GE(pid, 0);
    if (pid == 0) {
      close(ready[0]);
      // Synchronize after configuring signal policy so a timeout test cannot
      // accidentally terminate a child whose SIG_IGN has not been installed.
      struct sigaction action{};
      action.sa_handler = ignore_term ? SIG_IGN : SIG_DFL;
      sigemptyset(&action.sa_mask);
      if (sigaction(SIGTERM, &action, nullptr) < 0) _exit(2);
      const char byte = 'r';
      if (write(ready[1], &byte, 1) != 1) _exit(3);
      close(ready[1]);
      for (;;) pause();
    }
    close(ready[1]);
    char byte = 0;
    ASSERT_EQ(read(ready[0], &byte, 1), 1);
    close(ready[0]);
#if defined(__linux__)
    fd = static_cast<int>(syscall(SYS_pidfd_open, pid, 0));
#endif
    ASSERT_GE(fd, 0);
  }
  void TearDown() override {
    if (fd >= 0) {
      // Force kill belongs only to explicit cleanup of this fixture-owned
      // child. The production stop helper never escalates on timeout.
      EXPECT_TRUE(SignalProcessDescriptor(fd, ProcessSignal::kKill, &error));
      EXPECT_TRUE(WaitForProcessDescriptorExit(fd, 3s, &error)) << error;
#if defined(__FreeBSD__) && __FreeBSD_version >= 1501000
      int status = 0;
      EXPECT_EQ(pdwait(fd, &status, WEXITED, nullptr, nullptr), 0);
#else
      int status = 0;
      if (pid > 0) (void)waitpid(pid, &status, 0);
#endif
      close(fd);
    } else if (pid > 0) {
      // Only used if descriptor creation fails before tests begin. This child
      // is unreaped and caller-owned; its PID cannot have been reused yet.
      kill(pid, SIGKILL);
      (void)waitpid(pid, nullptr, 0);
    }
  }
  int fd = -1;
  pid_t pid = -1;
  std::string error;
};
TEST_F(ProcessDescriptorTest, ObservesLiveChildAndAcknowledgesTermination) {
  Start();
  bool alive = false;
  ASSERT_TRUE(ProcessDescriptorAlive(fd, &alive, &error)) << error;
  EXPECT_TRUE(alive);
  ASSERT_TRUE(StopProcessDescriptor(fd, 3s, &error)) << error;
  ASSERT_TRUE(ProcessDescriptorAlive(fd, &alive, &error));
  EXPECT_FALSE(alive);
  EXPECT_TRUE(StopProcessDescriptor(fd, 0ms, &error));
}
TEST_F(ProcessDescriptorTest, TimeoutRetainsLiveChildWithoutForceKill) {
  Start(true);
  const auto start = std::chrono::steady_clock::now();
  EXPECT_FALSE(StopProcessDescriptor(fd, 50ms, &error));
  EXPECT_LT(std::chrono::steady_clock::now() - start, 2s);
  bool alive = false;
  ASSERT_TRUE(ProcessDescriptorAlive(fd, &alive, &error));
  EXPECT_TRUE(alive);
  ASSERT_TRUE(SignalProcessDescriptor(fd, ProcessSignal::kKill, &error));
  EXPECT_TRUE(WaitForProcessDescriptorExit(fd, 3s, &error));
}
TEST_F(ProcessDescriptorTest, RejectsInvalidDeadlinesBeforeSignaling) {
  Start();
  EXPECT_FALSE(StopProcessDescriptor(fd, -1ms, &error));
  EXPECT_FALSE(StopProcessDescriptor(fd, 30001ms, &error));
  bool alive = false;
  ASSERT_TRUE(ProcessDescriptorAlive(fd, &alive, &error));
  EXPECT_TRUE(alive);
}
TEST_F(ProcessDescriptorTest, RefusesInvalidAndNonProcessDescriptors) {
  bool alive = true;
  EXPECT_FALSE(ProcessDescriptorAlive(-1, &alive, &error));
  EXPECT_FALSE(alive);
  EXPECT_FALSE(WaitForProcessDescriptorExit(-1, 0ms, &error));
  const int regular = open("/dev/null", O_RDONLY | O_CLOEXEC);
  ASSERT_GE(regular, 0);
  EXPECT_FALSE(ProcessDescriptorAlive(regular, &alive, &error));
  EXPECT_FALSE(StopProcessDescriptor(regular, 0ms, &error));
  close(regular);
  EXPECT_FALSE(ProcessDescriptorAlive(regular, &alive, &error));
#if defined(__linux__)
  const int proc_directory = open("/proc/self", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  ASSERT_GE(proc_directory, 0);
  EXPECT_FALSE(ProcessDescriptorAlive(proc_directory, &alive, &error));
  EXPECT_FALSE(SignalProcessDescriptor(proc_directory, ProcessSignal::kTerminate, &error));
  EXPECT_FALSE(SignalProcessDescriptor(proc_directory, ProcessSignal::kKill, &error));
  close(proc_directory);
#endif
}
TEST_F(ProcessDescriptorTest, ObservationDoesNotCloseOrTerminateTheProcess) {
  Start();
  EXPECT_FALSE(WaitForProcessDescriptorExit(fd, 0ms, &error));
  bool alive = false;
  EXPECT_TRUE(ProcessDescriptorAlive(fd, &alive, &error));
  EXPECT_TRUE(alive);
  EXPECT_GE(fcntl(fd, F_GETFD), 0);
}
}  // namespace
}  // namespace dang::native
