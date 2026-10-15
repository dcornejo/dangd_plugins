// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit reviewed unit-set policy, no bus, daemon or clock changes. */
#include <gtest/gtest.h>
#include "plugins/ntp/src/systemd_admission.h"
#include <thread>
namespace dang::ntp {
namespace {
using namespace std::chrono_literals;
SystemdTimeAuthorityPolicy Policy() {
  return {.owned_unit = "dangd-owned.service", .competing_units = {"one.service", "two.service"},
          .authority_owner = std::make_shared<int>(1), .admit_host_clock = [](std::string*) { return true; }};
}
TEST(SystemdAdmission, ValidatesWithoutCallingAuthorityOrInspector) {
  auto policy = Policy(); unsigned calls = 0; std::string error;
  policy.admit_host_clock = [&](std::string*) { ++calls; return true; };
  EXPECT_TRUE(ValidateSystemdTimeAuthorityPolicy(policy, &error));
  auto check = CreateSystemdTimeAuthorityCheck(policy,
      [&](std::string_view, auto, std::string*) { ++calls; return true; }, &error);
  EXPECT_TRUE(check); EXPECT_EQ(calls, 0U);
}
TEST(SystemdAdmission, RefusesIncompleteOversizedAndSelfConflictingPolicyBeforeCallbacks) {
  std::string error; unsigned calls = 0;
  for (unsigned variation = 0; variation < 10; ++variation) {
    auto policy = Policy();
    policy.admit_host_clock = [&](std::string*) { ++calls; return true; };
    switch (variation) {
      case 0: policy.owned_unit = "*.service"; break;
      case 1: policy.competing_units.clear(); break;
      case 2: policy.competing_units.push_back("one.service"); break;
      case 3: policy.competing_units.push_back(policy.owned_unit); break;
      case 4: policy.competing_units.push_back("../bad.service"); break;
      case 5: policy.authority_owner.reset(); break;
      case 6: policy.admit_host_clock = {}; break;
      case 7: policy.timeout = 0ms; break;
      case 8: policy.timeout = 30001ms; break;
      case 9: policy.competing_units.resize(17, "excess.service"); break;
    }
    EXPECT_FALSE(ValidateSystemdTimeAuthorityPolicy(policy, &error));
    EXPECT_FALSE(CreateSystemdTimeAuthorityCheck(policy,
        [&](std::string_view, auto, std::string*) { ++calls; return true; }, &error));
  }
  EXPECT_FALSE(CreateSystemdTimeAuthorityCheck(Policy(), {}, &error)); EXPECT_EQ(calls, 0U);
}
TEST(SystemdAdmission, FreezesUnitSetAndRetainsAuthorityAcrossCallerRelease) {
  auto policy = Policy(); std::weak_ptr<void> retained = policy.authority_owner;
  std::vector<std::string> inspected; unsigned admissions = 0; std::string error;
  policy.admit_host_clock = [&](std::string*) { ++admissions; return true; };
  auto check = CreateSystemdTimeAuthorityCheck(policy,
      [&](std::string_view unit, auto remaining, std::string*) {
        EXPECT_GT(remaining.count(), 0); EXPECT_LE(remaining, 5000ms);
        inspected.emplace_back(unit); return true;
      }, &error);
  policy.competing_units.clear(); policy.authority_owner.reset(); policy.admit_host_clock = {};
  ASSERT_TRUE(check); EXPECT_FALSE(retained.expired());
  EXPECT_TRUE(check(&error)); EXPECT_TRUE(check(&error));
  EXPECT_EQ(inspected, (std::vector<std::string>{"one.service", "two.service", "one.service", "two.service"}));
  EXPECT_EQ(admissions, 4U); check = {}; EXPECT_TRUE(retained.expired());
}
TEST(SystemdAdmission, MaskRefusalShortCircuitsAndAttributesExactUnit) {
  unsigned inspections = 0, admissions = 0; std::string error;
  auto policy = Policy(); policy.admit_host_clock = [&](std::string*) { ++admissions; return true; };
  auto check = CreateSystemdTimeAuthorityCheck(policy,
      [&](std::string_view, auto, std::string*) { ++inspections; return false; }, &error);
  EXPECT_FALSE(check(&error)); EXPECT_EQ(inspections, 1U); EXPECT_EQ(admissions, 1U);
  EXPECT_EQ(error, "competing service one.service: persistent inhibition refused");
  policy.admit_host_clock = [](std::string*) { return false; };
  check = CreateSystemdTimeAuthorityCheck(policy,
      [&](std::string_view, auto, std::string*) { ++inspections; return true; }, &error);
  EXPECT_FALSE(check(nullptr)); EXPECT_EQ(inspections, 1U);
}
TEST(SystemdAdmission, RevocationDuringScanNeverAcknowledgesCleanMasks) {
  auto policy = Policy(); bool admitted = true; unsigned checks = 0; std::string error;
  policy.admit_host_clock = [&](std::string*) { ++checks; return admitted; };
  auto check = CreateSystemdTimeAuthorityCheck(policy,
      [&](std::string_view, auto, std::string*) { admitted = false; return true; }, &error);
  EXPECT_FALSE(check(&error)); EXPECT_EQ(checks, 2U);
  EXPECT_EQ(error, "additional host clock authority refused");
}
TEST(SystemdAdmission, AggregateBudgetRejectsLateInspectorAndStopsFurtherCalls) {
  auto policy = Policy(); policy.timeout = 5ms; unsigned calls = 0; std::string error;
  auto check = CreateSystemdTimeAuthorityCheck(policy,
      [&](std::string_view, auto, std::string*) { ++calls; std::this_thread::sleep_for(10ms); return true; }, &error);
  EXPECT_FALSE(check(&error)); EXPECT_EQ(calls, 1U); EXPECT_NE(error.find("budget expired"), std::string::npos);
  calls = 0;
  policy.admit_host_clock = [](std::string*) { std::this_thread::sleep_for(10ms); return true; };
  check = CreateSystemdTimeAuthorityCheck(policy,
      [&](std::string_view, auto, std::string*) { ++calls; return true; }, &error);
  EXPECT_FALSE(check(&error)); EXPECT_EQ(calls, 0U);
}
TEST(SystemdAdmission, NativeFactoryRefusesMissingLifecycleAndUnsupportedPlatformWithoutAdmission) {
  std::string error;
  EXPECT_EQ(CreateSystemdAuthorityTimeService(nullptr, Policy(), &error), nullptr);
#if !defined(__linux__)
  class Service final : public TimeService {
   public:
    bool Active(bool*, std::string*) override { ADD_FAILURE(); return false; }
    bool SetActive(bool, std::string*) override { ADD_FAILURE(); return false; }
  };
  EXPECT_EQ(CreateSystemdAuthorityTimeService(std::make_unique<Service>(), Policy(), &error), nullptr);
#endif
}
}
}
