// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Native pinned-executable launch tests, never time-daemon activation. */
#include <gtest/gtest.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__FreeBSD__)
#include <sys/param.h>
#include <sys/procdesc.h>
#endif
#include <cerrno>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include "plugins/common/process_descriptor.h"
#include "plugins/common/process_launch.h"
namespace dang::native {
namespace {
using namespace std::chrono_literals;
TEST(ClockJailPolicyTest, RejectsMissingAndUnsupportedAuthorityWithoutLaunch) {
  std::string error;
  EXPECT_FALSE(ValidateClockDeniedJail(0, &error)); EXPECT_FALSE(error.empty());
  EXPECT_FALSE(ValidateClockDeniedJail(-1, &error));
#if !defined(__FreeBSD__)
  EXPECT_FALSE(ValidateClockDeniedJail(1, &error));
#endif
}
class ProcessLaunchTest : public testing::Test {
 protected:
  void SetUp() override {
    const char* fixture = std::getenv("DANG_TEST_PROCESS_FIXTURE");
    ASSERT_NE(fixture, nullptr);
    executable = fixture;
    fd = open(executable.c_str(), O_RDONLY | O_CLOEXEC);
    ASSERT_GE(fd, 0);
    char pattern[] = "/tmp/dang-process-launch-XXXXXX";
    const char* created = mkdtemp(pattern);
    ASSERT_NE(created, nullptr);
    root = created;
    ready = root + "/ready";
  }
  void TearDown() override {
    if (child.descriptor >= 0) {
      EXPECT_TRUE(SignalProcessDescriptor(child.descriptor, ProcessSignal::kKill, &error));
      EXPECT_TRUE(WaitForProcessDescriptorExit(child.descriptor, 3s, &error)) << error;
#if defined(__FreeBSD__) && __FreeBSD_version >= 1501000
      int status = 0;
      EXPECT_EQ(pdwait(child.descriptor, &status, WEXITED, nullptr, nullptr), 0);
#else
      int status = 0;
      if (child.pid > 0) (void)waitpid(child.pid, &status, 0);
#endif
      close(child.descriptor);
    } else if (child.pid > 0) {
      // Launch closes the gate on descriptor-creation failure, so this child
      // exits without executing. No numeric-PID signal is needed for cleanup.
      (void)waitpid(child.pid, nullptr, 0);
    }
    if (fd >= 0) close(fd);
    if (!root.empty()) std::filesystem::remove_all(root);
  }
  bool Ready() {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline) {
      if (std::filesystem::exists(ready)) return true;
      bool alive = false;
      if (!ProcessDescriptorAlive(child.descriptor, &alive, &error) || !alive)
        return false;
      std::this_thread::sleep_for(5ms);
    }
    return false;
  }
  int fd = -1;
  LaunchedProcess child;
  std::string root, ready, executable, error;
};
TEST_F(ProcessLaunchTest, ExecutesPinnedImageAndAcknowledgesExplicitStop) {
  ASSERT_TRUE(LaunchProcessDescriptor(fd, {executable, ready}, 3s, &child, &error)) << error;
  ASSERT_TRUE(Ready()) << error;
  EXPECT_GE(fcntl(fd, F_GETFD), 0);  // Borrowed executable stays caller-owned.
  EXPECT_TRUE(StopProcessDescriptor(child.descriptor, 3s, &error)) << error;
}
TEST_F(ProcessLaunchTest, ClearsEnvironmentAndInheritedApplicationDescriptors) {
  const char* previous = std::getenv("DANG_LAUNCH_SECRET");
  const bool existed = previous != nullptr;
  const std::string saved = previous ? previous : "";
  ASSERT_EQ(setenv("DANG_LAUNCH_SECRET", "private-launch-secret", 1), 0);
  const int high = fcntl(fd, F_DUPFD, 200);  // Deliberately NOT close-on-exec.
  ASSERT_GE(high, 200);
  const bool launched = LaunchProcessDescriptor(fd, {executable, ready}, 3s, &child, &error);
  close(high);
  if (existed) setenv("DANG_LAUNCH_SECRET", saved.c_str(), 1);
  else unsetenv("DANG_LAUNCH_SECRET");
  ASSERT_TRUE(launched) << error;
  EXPECT_TRUE(Ready()) << error;
}
TEST_F(ProcessLaunchTest, ResetsIgnoredAndBlockedTerminationSignal) {
  struct sigaction ignored{}, previous{};
  ignored.sa_handler = SIG_IGN;
  sigemptyset(&ignored.sa_mask);
  ASSERT_EQ(sigaction(SIGTERM, &ignored, &previous), 0);
  sigset_t blocked, original;
  sigemptyset(&blocked);
  sigaddset(&blocked, SIGTERM);
  ASSERT_EQ(sigprocmask(SIG_BLOCK, &blocked, &original), 0);
  const bool launched = LaunchProcessDescriptor(fd, {executable, ready}, 3s, &child, &error);
  sigprocmask(SIG_SETMASK, &original, nullptr);
  sigaction(SIGTERM, &previous, nullptr);
  ASSERT_TRUE(launched) << error;
  ASSERT_TRUE(Ready()) << error;
  EXPECT_TRUE(StopProcessDescriptor(child.descriptor, 3s, &error)) << error;
}
TEST_F(ProcessLaunchTest, ExecutesWhileAnotherParentThreadAllocates) {
  std::atomic<bool> stop{false};
  std::atomic<std::size_t> work{0};
  std::thread worker([&] {
    while (!stop.load()) {
      std::string allocation(8192, 'x');
      allocation.append(8192, 'y');
      work.fetch_add(allocation.size());
    }
  });
  while (work.load() == 0) std::this_thread::yield();
  const bool launched = LaunchProcessDescriptor(fd, {executable, ready}, 3s, &child, &error);
  stop.store(true);
  worker.join();
  ASSERT_TRUE(launched) << error;
  EXPECT_TRUE(Ready()) << error;
}
TEST_F(ProcessLaunchTest, DoesNotDependOnDefaultChildNotificationPolicy) {
  struct sigaction ignored{}, previous{};
  ignored.sa_handler = SIG_IGN;
  sigemptyset(&ignored.sa_mask);
  ASSERT_EQ(sigaction(SIGCHLD, &ignored, &previous), 0);
  const bool launched = LaunchProcessDescriptor(fd, {executable, ready}, 3s, &child, &error);
  sigaction(SIGCHLD, &previous, nullptr);
  ASSERT_TRUE(launched) << error;
  EXPECT_TRUE(Ready()) << error;
}
TEST_F(ProcessLaunchTest, ReportsExecFailureWithoutArgumentsAndRetainsChild) {
  const std::string broken = root + "/broken";
  {
    std::ofstream out(broken, std::ios::binary);
    out.write("\177ELFbad", 7);
  }
  ASSERT_EQ(chmod(broken.c_str(), 0700), 0);
  const int invalid_image = open(broken.c_str(), O_RDONLY | O_CLOEXEC);
  ASSERT_GE(invalid_image, 0);
  const bool launched = LaunchProcessDescriptor(
      invalid_image, {broken, "private-launch-secret"}, 3s, &child, &error);
  close(invalid_image);
  EXPECT_FALSE(launched);
  EXPECT_GE(child.descriptor, 0);
  EXPECT_GT(child.pid, 0);
  EXPECT_EQ(error.find("private-launch-secret"), std::string::npos);
  EXPECT_NE(error.find("launch failed"), std::string::npos);
}
TEST_F(ProcessLaunchTest, RefusesScriptsAndSetIdImagesBeforeFork) {
  const std::string script = root + "/script";
  std::ofstream(script) << "#!/bin/sh\nexit 0\n";
  ASSERT_EQ(chmod(script.c_str(), 0700), 0);
  const int script_fd = open(script.c_str(), O_RDONLY | O_CLOEXEC);
  ASSERT_GE(script_fd, 0);
  EXPECT_FALSE(LaunchProcessDescriptor(script_fd, {script}, 3s, &child, &error));
  close(script_fd);
  EXPECT_EQ(child.pid, -1);
  const std::string image = root + "/setid";
  std::filesystem::copy_file(executable, image);
  ASSERT_EQ(chmod(image.c_str(), 04700), 0);
  const int setid_fd = open(image.c_str(), O_RDONLY | O_CLOEXEC);
  ASSERT_GE(setid_fd, 0);
  EXPECT_FALSE(LaunchProcessDescriptor(setid_fd, {image, ready}, 3s, &child, &error));
  close(setid_fd);
  EXPECT_EQ(child.pid, -1);
}
}  // namespace
}  // namespace dang::native
