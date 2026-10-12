// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Real owned children, harmless fixture; no time daemon or clock use. */
#include <gtest/gtest.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <signal.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include "plugins/ntp/src/process_time_service.h"
#include "plugins/common/process_descriptor.h"
#include "plugins/common/process_release.h"
namespace dang::ntp {
namespace {
using namespace std::chrono_literals;
class ProcessTimeServiceTest : public testing::Test {
 protected:
  void SetUp() override {
    const char* fixture = std::getenv("DANG_TEST_PROCESS_FIXTURE");
    ASSERT_NE(fixture, nullptr);
    executable = fixture;
    fd = open(fixture, O_RDONLY | O_CLOEXEC);
    ASSERT_GE(fd, 0);
    char pattern[] = "/tmp/dang-process-service-XXXXXX";
    const char* created = mkdtemp(pattern);
    ASSERT_NE(created, nullptr);
    root = created; ready = root + "/ready";
  }
  void TearDown() override {
    if (child.descriptor >= 0) {
      EXPECT_TRUE(native::SignalProcessDescriptor(child.descriptor, native::ProcessSignal::kKill, &error));
      EXPECT_TRUE(native::WaitForProcessDescriptorExit(child.descriptor, 3s, &error));
      EXPECT_TRUE(native::ReleaseExitedProcess(&child, &error)) << error;
    }
    if (fd >= 0) close(fd);
    if (!root.empty()) std::filesystem::remove_all(root);
  }
  bool Ready() {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline) {
      if (std::filesystem::exists(ready)) return true;
      std::this_thread::sleep_for(5ms);
    }
    return false;
  }
  int fd = -1;
  native::LaunchedProcess child;
  std::string executable, root, ready, error;
};
TEST_F(ProcessTimeServiceTest, StartIsIdempotentAndStopReleasesBeforeRestart) {
  ProcessTimeService service(fd, {executable, ready}, child, 3s);
  bool active = true;
  ASSERT_TRUE(service.Active(&active, &error)); EXPECT_FALSE(active);
  ASSERT_TRUE(service.SetActive(true, &error)) << error; ASSERT_TRUE(Ready());
  const auto pid = child.pid;
  ASSERT_TRUE(service.SetActive(true, &error)); EXPECT_EQ(child.pid, pid);
  ASSERT_TRUE(service.SetActive(false, &error)) << error;
  EXPECT_EQ(child.descriptor, -1); EXPECT_EQ(child.pid, -1);
  ASSERT_TRUE(service.SetActive(false, &error));
  ASSERT_EQ(unlink(ready.c_str()), 0);
  ASSERT_TRUE(service.SetActive(true, &error)); ASSERT_TRUE(Ready());
  ASSERT_TRUE(service.SetActive(false, &error)) << error;
}
TEST_F(ProcessTimeServiceTest, UnexpectedExitRequiresExplicitRecoveryBeforeRestart) {
  ProcessTimeService service(fd, {executable, ready}, child, 3s);
  ASSERT_TRUE(service.SetActive(true, &error)); ASSERT_TRUE(Ready());
  ASSERT_TRUE(native::SignalProcessDescriptor(child.descriptor, native::ProcessSignal::kKill, &error));
  ASSERT_TRUE(native::WaitForProcessDescriptorExit(child.descriptor, 3s, &error));
  const auto descriptor = child.descriptor;
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_EQ(child.descriptor, descriptor);
  ASSERT_TRUE(service.SetActive(false, &error)) << error;
  EXPECT_EQ(child.descriptor, -1);
}
TEST_F(ProcessTimeServiceTest, FailedExecRetainsChildAndBlocksImplicitReplay) {
  const std::string broken = root + "/broken";
  { std::ofstream out(broken, std::ios::binary); out.write("\177ELFbad", 7); }
  ASSERT_EQ(chmod(broken.c_str(), 0700), 0);
  const int image = open(broken.c_str(), O_RDONLY | O_CLOEXEC);
  ASSERT_GE(image, 0);
  ProcessTimeService service(image, {broken}, child, 3s);
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_GE(child.descriptor, 0);
  const auto pid = child.pid;
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_EQ(child.pid, pid);
  ASSERT_TRUE(service.SetActive(false, &error)) << error;
  EXPECT_EQ(child.descriptor, -1);
  close(image);
}
TEST_F(ProcessTimeServiceTest, RefusesAdoptionAndInvalidPolicyWithoutMutation) {
  native::LaunchedProcess foreign{fd, 123};
  ProcessTimeService adopted(fd, {executable, ready}, foreign, 3s);
  EXPECT_FALSE(adopted.SetActive(false, &error)); EXPECT_EQ(foreign.descriptor, fd);
  ProcessTimeService invalid(fd, {executable, ready}, child, 0ms);
  EXPECT_FALSE(invalid.SetActive(true, &error)); EXPECT_EQ(child.pid, -1);
}
TEST_F(ProcessTimeServiceTest, DestructorNeverStopsOrClosesLiveChild) {
  {
    ProcessTimeService service(fd, {executable, ready}, child, 3s);
    ASSERT_TRUE(service.SetActive(true, &error)); ASSERT_TRUE(Ready());
  }
  bool alive = false;
  ASSERT_TRUE(native::ProcessDescriptorAlive(child.descriptor, &alive, &error));
  EXPECT_TRUE(alive);
  EXPECT_FALSE(native::ReleaseExitedProcess(&child, &error));
  EXPECT_GE(child.descriptor, 0);
}
TEST_F(ProcessTimeServiceTest, StopTimeoutRetainsAuthorityWithoutForceOrDuplicateLaunch) {
  ProcessTimeService service(fd, {executable, ready, "--ignore-term"}, child, 30ms);
  ASSERT_TRUE(service.SetActive(true, &error)); ASSERT_TRUE(Ready());
  const auto descriptor = child.descriptor;
  EXPECT_FALSE(service.SetActive(false, &error)); EXPECT_EQ(child.descriptor, descriptor);
  bool active = false;
  ASSERT_TRUE(service.Active(&active, &error)); EXPECT_TRUE(active);
  ASSERT_TRUE(service.SetActive(true, &error)); EXPECT_EQ(child.descriptor, descriptor);
  // Force is an explicit test-owner decision, never the service's escalation.
  ASSERT_TRUE(native::SignalProcessDescriptor(child.descriptor, native::ProcessSignal::kKill, &error));
  ASSERT_TRUE(native::WaitForProcessDescriptorExit(child.descriptor, 3s, &error));
  ASSERT_TRUE(service.SetActive(false, &error)) << error;
  EXPECT_EQ(child.descriptor, -1);
}
TEST_F(ProcessTimeServiceTest, ReleasesExitedChildUnderIgnoredSigchldPolicy) {
  struct sigaction ignored{}, previous{};
  ignored.sa_handler = SIG_IGN;
  sigemptyset(&ignored.sa_mask);
  ASSERT_EQ(sigaction(SIGCHLD, &ignored, &previous), 0);
  struct Restore { struct sigaction previous; ~Restore() { sigaction(SIGCHLD, &previous, nullptr); } } restore{previous};
  ProcessTimeService service(fd, {executable, ready}, child, 3s);
  ASSERT_TRUE(service.SetActive(true, &error)); ASSERT_TRUE(Ready());
  ASSERT_TRUE(service.SetActive(false, &error)) << error;
  EXPECT_EQ(child.descriptor, -1);
}
}  // namespace
}  // namespace dang::ntp
