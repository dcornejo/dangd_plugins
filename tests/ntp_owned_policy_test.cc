// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Pure clock-policy admission checks; no daemon or clock operation. */
#include <gtest/gtest.h>
#include "plugins/ntp/src/freebsd/ntpd_owned.h"
namespace dang::ntp {
namespace {
NtpdOwnedPolicy Policy() {
  NtpdOwnedPolicy policy;
  policy.directory = "/var/lib/dangd/ntp"; policy.clock_jail = 1;
  policy.confinement_owner = std::make_shared<int>(1);
  policy.probe = [](const std::string&, std::uint16_t, std::chrono::milliseconds,
                    NtpReadiness*, std::string*) { return false; };
  return policy;
}
TEST(OwnedClockPolicy, DefaultsToDeniedJailNeverImplicitHostAuthority) {
  auto policy = Policy(); std::string error;
  EXPECT_EQ(policy.clock_policy, NtpdClockPolicy::kClockDeniedJail);
  EXPECT_TRUE(ValidateNtpdOwnedPolicy(policy, &error));
  policy.clock_jail = 0; EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
  policy.clock_jail = 1; unsigned calls = 0;
  policy.admit_host_clock = [&](std::string*) { ++calls; return true; };
  EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error)); EXPECT_EQ(calls, 0U);
}
TEST(OwnedClockPolicy, ExplicitHostModeRejectsTestConfinementAndOverrides) {
  auto policy = Policy(); std::string error; unsigned calls = 0;
  policy.clock_policy = NtpdClockPolicy::kHostClockDiscipline; policy.clock_jail = 0;
  EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
  policy.admit_host_clock = [&](std::string*) { ++calls; return true; };
  EXPECT_TRUE(ValidateNtpdOwnedPolicy(policy, &error)); EXPECT_EQ(calls, 0U);
  policy.clock_jail = 1; EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
  policy.clock_jail = 0; policy.allow_temporary_ancestors = true;
  EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
  policy.allow_temporary_ancestors = false; policy.native_prefix = "disable monitor\n";
  EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error)); EXPECT_EQ(calls, 0U);
}
TEST(OwnedClockPolicy, MissingAuthorityProbeInvalidBoundsAndUnknownModeRefuse) {
  auto policy = Policy(); std::string error;
  policy.confinement_owner.reset(); EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
  policy = Policy(); policy.probe = {}; EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
  for (auto timeout : {std::chrono::milliseconds(0), std::chrono::milliseconds(30001)}) {
    policy = Policy(); policy.process_timeout = timeout;
    EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
    policy = Policy(); policy.readiness_timeout = timeout;
    EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
  }
  policy = Policy(); policy.clock_policy = static_cast<NtpdClockPolicy>(99);
  EXPECT_FALSE(ValidateNtpdOwnedPolicy(policy, &error));
}
}
}
