// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Canonical identity and explicit cleanup tests, no bus or daemon. */
#include <gtest/gtest.h>
#include "plugins/ntp/src/unit_bound_time_service.h"
namespace dang::ntp {
namespace {
struct State {
  std::string canonical = "owned.service";
  bool active = false, identity_ok = true, observe_ok = true, change_ok = true;
  std::function<void()> during_observe, during_change;
  std::vector<std::string> units;
  std::vector<bool> changes;
};
UnitTimeOperations Operations(const std::shared_ptr<State>& state) {
  return {
    .canonical = [state](std::string_view unit, std::string* output, std::string* error) {
      state->units.emplace_back(unit); *output = state->canonical;
      if (!state->identity_ok && error) *error = "identity unavailable";
      return state->identity_ok;
    },
    .observe = [state](std::string_view unit, bool* output, std::string* error) {
      state->units.emplace_back(unit); *output = state->active;
      if (state->during_observe) state->during_observe();
      if (!state->observe_ok && error) *error = "activity unavailable";
      return state->observe_ok;
    },
    .change = [state](std::string_view unit, bool active, std::string* error) {
      state->units.emplace_back(unit); state->changes.push_back(active); state->active = active;
      if (state->during_change) state->during_change();
      if (!state->change_ok && error) *error = "change failed";
      return state->change_ok;
    }};
}
TEST(UnitBoundTime, FreezesNameAndOperationsWithoutConstructionOrDestructorCalls) {
  auto state = std::make_shared<State>(); std::weak_ptr<State> retained = state;
  std::string name = "owned.service", error;
  auto service = CreateUnitBoundTimeService(name, Operations(state), &error);
  ASSERT_NE(service, nullptr); EXPECT_TRUE(state->units.empty()); name = "other.service";
  EXPECT_TRUE(service->SetActive(true, &error));
  bool active = false; EXPECT_TRUE(service->Active(&active, &error)); EXPECT_TRUE(active);
  EXPECT_TRUE(service->SetActive(false, &error));
  EXPECT_EQ(state->units.size(), 9U);
  for (const auto& unit : state->units) EXPECT_EQ(unit, "owned.service");
  state.reset(); EXPECT_FALSE(retained.expired()); service.reset(); EXPECT_TRUE(retained.expired());
}
TEST(UnitBoundTime, InvalidNameOrIncompleteOperationsRefuseWithoutCallbacks) {
  auto state = std::make_shared<State>(); std::string error;
  EXPECT_EQ(CreateUnitBoundTimeService("*.service", Operations(state), &error), nullptr);
  for (unsigned variation = 0; variation < 3; ++variation) {
    auto operations = Operations(state);
    if (variation == 0) operations.canonical = {};
    if (variation == 1) operations.observe = {};
    if (variation == 2) operations.change = {};
    EXPECT_EQ(CreateUnitBoundTimeService("owned.service", std::move(operations), &error), nullptr);
  }
  EXPECT_TRUE(state->units.empty());
}
TEST(UnitBoundTime, AliasCannotObserveStartOrStopAnUnrelatedCanonicalUnit) {
  auto state = std::make_shared<State>(); state->canonical = "different.service";
  auto service = CreateUnitBoundTimeService("owned.service", Operations(state), nullptr);
  bool active = true; std::string error;
  EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_FALSE(service->SetActive(false, &error));
  EXPECT_TRUE(state->changes.empty()); EXPECT_EQ(state->units.size(), 3U);
  EXPECT_NE(error.find("canonical owned unit"), std::string::npos);
}
TEST(UnitBoundTime, IdentityChangeDuringObservationDiscardsStaleActivity) {
  auto state = std::make_shared<State>(); state->active = true;
  state->during_observe = [raw = state.get()] { raw->canonical = "different.service"; };
  auto service = CreateUnitBoundTimeService("owned.service", Operations(state), nullptr);
  bool active = true;
  EXPECT_FALSE(service->Active(&active, nullptr)); EXPECT_FALSE(active); EXPECT_TRUE(state->changes.empty());
}
TEST(UnitBoundTime, IdentityChangeAfterMutationFailsWithoutImplicitUndoOrAliasCleanup) {
  auto state = std::make_shared<State>();
  state->during_change = [raw = state.get()] { raw->canonical = "different.service"; };
  auto service = CreateUnitBoundTimeService("owned.service", Operations(state), nullptr);
  std::string error;
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_FALSE(service->SetActive(false, &error)); EXPECT_EQ(state->changes, std::vector<bool>{true});
  state->canonical = "owned.service"; state->during_change = {};
  EXPECT_TRUE(service->SetActive(false, &error)); EXPECT_FALSE(state->active);
  EXPECT_EQ(state->changes, (std::vector<bool>{true, false}));
}
TEST(UnitBoundTime, UnderlyingFailurePreservesDiagnosticAndNeverRetries) {
  auto state = std::make_shared<State>(); std::string error;
  auto service = CreateUnitBoundTimeService("owned.service", Operations(state), &error);
  EXPECT_FALSE(service->Active(nullptr, &error)); EXPECT_TRUE(state->units.empty());
  state->identity_ok = false;
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_EQ(error, "identity unavailable");
  EXPECT_TRUE(state->changes.empty()); state->identity_ok = true; state->change_ok = false;
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_EQ(error, "change failed");
  EXPECT_EQ(state->changes, std::vector<bool>{true}); state->observe_ok = false;
  bool active = true; EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_EQ(error, "activity unavailable");
}
TEST(UnitBoundTime, NativeFactoryRefusesInvalidPolicyOrUnsupportedPlatformWithoutAdmission) {
  SystemdTimeAuthorityPolicy policy;
  unsigned calls = 0; std::string error;
  policy.owned_unit = "owned.service"; policy.authority_owner = std::make_shared<int>(1);
  policy.admit_host_clock = [&](std::string*) { ++calls; return true; };
  EXPECT_EQ(CreateUnitBoundSystemdAuthorityTimeService(policy, &error), nullptr);
#if !defined(__linux__)
  policy.competing_units = {"competitor.service"};
  EXPECT_EQ(CreateUnitBoundSystemdAuthorityTimeService(policy, &error), nullptr);
#endif
  EXPECT_EQ(calls, 0U);
}
}
}
