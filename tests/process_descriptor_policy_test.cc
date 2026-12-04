// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Portable rejection policy for the native process-descriptor boundary. */
#include <gtest/gtest.h>
#include <fcntl.h>
#include <unistd.h>
#include "plugins/common/process_descriptor.h"
namespace dang::native {
TEST(ProcessDescriptorPolicy, RejectsMissingOutputAndInvalidDescriptor) {
  std::string error;
  EXPECT_FALSE(ProcessDescriptorAlive(-1, nullptr, &error));
  bool alive = true;
  EXPECT_FALSE(ProcessDescriptorAlive(-1, &alive, &error));
  EXPECT_FALSE(alive);
}
TEST(ProcessDescriptorPolicy, RejectsTimeoutOutsideBoundedContract) {
  std::string error;
  EXPECT_FALSE(StopProcessDescriptor(-1, std::chrono::milliseconds(-1), &error));
  EXPECT_NE(error.find("timeout"), std::string::npos);
  EXPECT_FALSE(WaitForProcessDescriptorExit(
      -1, std::chrono::milliseconds(30001), &error));
  EXPECT_NE(error.find("timeout"), std::string::npos);
}
TEST(ProcessDescriptorPolicy, RejectsOrdinaryFileAndUnsupportedSignal) {
  const int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
  ASSERT_GE(fd, 0);
  bool alive = true;
  std::string error;
  EXPECT_FALSE(ProcessDescriptorAlive(fd, &alive, &error));
  EXPECT_FALSE(alive);
  EXPECT_FALSE(SignalProcessDescriptor(fd, static_cast<ProcessSignal>(99), &error));
  EXPECT_EQ(error, "unsupported process signal");
  EXPECT_GE(fcntl(fd, F_GETFD), 0);
  close(fd);
}
TEST(ProcessDescriptorPolicy, PidfdIdentityRequiresOneExactPositivePid) {
  std::string error = "stale";
  EXPECT_TRUE(ValidateLinuxPidfdIdentity("pos:0\nPid:\t42\nNSpid:\t42\n", 42, &error));
  EXPECT_TRUE(error.empty());
  EXPECT_TRUE(ValidateLinuxPidfdIdentity("Pid: 42 \t", 42, nullptr));
  for (const auto* text : {"", "Pid:\n", "NSpid:42\n", "Pid:42\nPid:42\n",
       "Pid:0\n", "Pid:-1\n", "Pid:+42\n", "Pid:43\n", "Pid:42 43\n",
       "Pid:42junk\n", "Pid:42\r\n", "Pid:999999999999999999999999\n"})
    EXPECT_FALSE(ValidateLinuxPidfdIdentity(text, 42, &error));
}
TEST(ProcessDescriptorPolicy, PidfdIdentityBoundsAndDiagnosticsNeverEchoContents) {
  std::string error;
  EXPECT_FALSE(ValidateLinuxPidfdIdentity("Pid:42\n", -1, &error));
  EXPECT_FALSE(ValidateLinuxPidfdIdentity("Pid:42\n" + std::string(65536, 'x'), 42, &error));
  EXPECT_FALSE(ValidateLinuxPidfdIdentity(std::string("Pid:42\n") + '\0', 42, &error));
  EXPECT_FALSE(ValidateLinuxPidfdIdentity("Pid:private-secret\n", 42, &error));
  EXPECT_EQ(error.find("private-secret"), std::string::npos);
}
}  // namespace dang::native
