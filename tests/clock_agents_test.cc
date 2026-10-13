// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Pure clock-agent veto tests, never signals or time operations. */
#include <gtest/gtest.h>
#include "plugins/common/clock_agents.h"
#include <unistd.h>
namespace dang::native {
TEST(ClockAgents, HostAgentBlocksWithAttributedIdentityWithoutJailProbe) {
  std::string error; unsigned calls = 0;
  std::vector<ClockProcess> processes{{"sshd", 12, 0}, {"ntpd", 42, 0}};
  EXPECT_FALSE(RefuseKnownClockAgents(processes, [&](int, std::string*) { ++calls; return true; }, &error));
  EXPECT_NE(error.find("ntpd (pid 42, jail 0)"), std::string::npos); EXPECT_EQ(calls, 0U);
}
TEST(ClockAgents, JailAgentRequiresClockDenialNeverAssumesIsolation) {
  std::string error; std::vector<ClockProcess> processes{{"chronyd", 42, 7}};
  EXPECT_FALSE(RefuseKnownClockAgents(processes, {}, &error));
  EXPECT_FALSE(RefuseKnownClockAgents(processes, [](int, std::string*) { return false; }, &error));
  EXPECT_TRUE(RefuseKnownClockAgents(processes, [](int jail, std::string*) { return jail == 7; }, &error));
  processes.push_back({"qemu-ga", 43, 0});
  EXPECT_FALSE(RefuseKnownClockAgents(processes, [](int, std::string*) { return true; }, &error));
}
TEST(ClockAgents, MalformedIdentityFailsAndUnknownProcessesDoNotProveExclusivity) {
  std::string error; std::vector<ClockProcess> processes{{"custom-agent", 42, 0}};
  EXPECT_TRUE(RefuseKnownClockAgents(processes, {}, &error));
  for (auto process : {ClockProcess{"ntpd", 0, 0}, ClockProcess{"ntpd", 1, -1},
                       ClockProcess{std::string("ntpd\0other", 10), 1, 0}}) {
    processes = {process}; EXPECT_FALSE(RefuseKnownClockAgents(processes, {}, &error));
  }
}
TEST(ClockAgents, SnapshotRefusesMissingOutputOrUnavailableHostVisibility) {
  std::string error; EXPECT_FALSE(ReadHostClockProcesses(nullptr, &error));
  bool inspect_allowed = false;
#if defined(__FreeBSD__)
  inspect_allowed = geteuid() == 0;
#endif
  if (!inspect_allowed) {
    std::vector<ClockProcess> output{{"stale", 42, 0}};
    EXPECT_FALSE(ReadHostClockProcesses(&output, &error)); EXPECT_TRUE(output.empty());
  }
}
TEST(ClockAgents, OwnedExemptionRefusesPartialOrForgedAuthorityAndClearsOutput) {
  std::string error;
  EXPECT_FALSE(ReadOtherHostClockProcesses({}, nullptr, &error));
  for (const auto& child : {LaunchedProcess{-1, 42}, LaunchedProcess{0, -1},
                           LaunchedProcess{0, 1}, LaunchedProcess{-2, -1}}) {
    std::vector<ClockProcess> output{{"stale", 42, 0}};
    EXPECT_FALSE(ReadOtherHostClockProcesses(child, &output, &error)); EXPECT_TRUE(output.empty());
    EXPECT_FALSE(CheckHostClockAgents(child, &error));
  }
}
}
