// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Portable pre-mutation rejection policy for native executable launch. */
#include <gtest/gtest.h>
#include "plugins/common/process_launch.h"
namespace dang::native {
TEST(ProcessLaunchPolicy, RejectsMissingOrNonemptyOutput) {
  std::string error;
  EXPECT_FALSE(LaunchProcessDescriptor(-1, {}, std::chrono::seconds(1), nullptr, &error));
  LaunchedProcess existing{.descriptor = 99, .pid = 123};
  EXPECT_FALSE(LaunchProcessDescriptor(-1, {}, std::chrono::seconds(1), &existing, &error));
  EXPECT_EQ(existing.descriptor, 99);
  EXPECT_EQ(existing.pid, 123);
}
TEST(ProcessLaunchPolicy, RejectsUnboundedOrAmbiguousArguments) {
  LaunchedProcess child;
  std::string error;
  for (const std::vector<std::string>& args :
       {std::vector<std::string>{}, {"relative"}, {"/program", std::string(65537, 'a')},
        {"/program", std::string("a\0b", 3)}}) {
    EXPECT_FALSE(LaunchProcessDescriptor(-1, args, std::chrono::seconds(1), &child, &error));
    EXPECT_EQ(child.pid, -1);
  }
  EXPECT_FALSE(LaunchProcessDescriptor(-1, std::vector<std::string>(65, "/program"),
                                       std::chrono::seconds(1), &child, &error));
}
TEST(ProcessLaunchPolicy, RejectsInvalidDeadlinesBeforeMutation) {
  LaunchedProcess child;
  std::string error;
  for (const auto timeout : {std::chrono::milliseconds(-1), std::chrono::milliseconds(0),
                             std::chrono::milliseconds(30001)}) {
    EXPECT_FALSE(LaunchProcessDescriptor(-1, {"/program"}, timeout, &child, &error));
    EXPECT_NE(error.find("timeout"), std::string::npos);
    EXPECT_EQ(child.pid, -1);
    EXPECT_EQ(child.descriptor, -1);
  }
}
TEST(ProcessLaunchPolicy, RejectsInvalidOrUnsupportedClockJailsBeforeFork) {
  LaunchedProcess child;
  std::string error;
  EXPECT_FALSE(LaunchProcessDescriptor(-1, {"/program"}, std::chrono::seconds(1), &child, &error, -1));
  EXPECT_EQ(error, "invalid clock-denied jail ID");
#if !defined(__FreeBSD__)
  EXPECT_FALSE(LaunchProcessDescriptor(-1, {"/program"}, std::chrono::seconds(1), &child, &error, 1));
  EXPECT_EQ(error, "clock-denied jail launch requires FreeBSD");
#endif
  EXPECT_EQ(child.pid, -1); EXPECT_EQ(child.descriptor, -1);
}
}  // namespace dang::native
