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
}  // namespace dang::native
