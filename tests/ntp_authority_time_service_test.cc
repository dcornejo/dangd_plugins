// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Stale authority refusal and explicit cleanup, without clocks/daemons. */
#include <gtest/gtest.h>
#include "plugins/ntp/src/authority_time_service.h"
#include "plugins/ntp/src/ready_time_service.h"
#include <vector>
namespace dang::ntp {
namespace {
class Lifecycle final : public TimeService {
 public:
  bool active = false, acknowledge = true;
  std::vector<bool> requests;
  bool Active(bool* value, std::string*) override { *value = active; return true; }
  bool SetActive(bool value, std::string* error) override {
    requests.push_back(value); active = value;
    if (!acknowledge && error) *error = "underlying activation failed";
    return acknowledge;
  }
};
TEST(ActivationAuthority, RevocationBeforeStartBlocksMutationButAllowsObservationAndStop) {
  auto lifecycle = std::make_unique<Lifecycle>(); auto* raw = lifecycle.get();
  unsigned checks = 0; std::string error;
  AuthorityTimeService service(std::move(lifecycle), [&](std::string*) { ++checks; return false; });
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_TRUE(raw->requests.empty());
  EXPECT_EQ(error, "time-service activation authority refused");
  bool active = true; EXPECT_TRUE(service.Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_TRUE(service.SetActive(false, &error)); EXPECT_EQ(checks, 1U);
  EXPECT_EQ(raw->requests, std::vector<bool>({false}));
}
TEST(ActivationAuthority, EachActivationRechecksBeforeAndAfterWithoutCachingSuccess) {
  auto lifecycle = std::make_unique<Lifecycle>(); auto* raw = lifecycle.get();
  bool admitted = true; unsigned checks = 0; std::string error;
  AuthorityTimeService service(std::move(lifecycle), [&](std::string*) { ++checks; return admitted; });
  EXPECT_TRUE(service.SetActive(true, &error)); EXPECT_EQ(checks, 2U);
  EXPECT_TRUE(service.SetActive(true, &error)); EXPECT_EQ(checks, 4U);
  admitted = false;
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_EQ(checks, 5U);
  EXPECT_EQ(raw->requests, std::vector<bool>({true, true}));
}
TEST(ActivationAuthority, LossDuringActualReadinessFailsAcknowledgementWithoutAutomaticUndo) {
  Lifecycle lifecycle; bool admitted = true, revoke_during_probe = true;
  unsigned probes = 0, checks = 0;
  std::string error;
  auto ready = std::make_unique<ReadyTimeService>(lifecycle, "127.0.0.1", 123,
      std::chrono::milliseconds(20), [&](const std::string&, std::uint16_t,
      std::chrono::milliseconds, NtpReadiness* result, std::string*) {
        ++probes; if (revoke_during_probe) admitted = false;
        *result = {3, 0, false}; return true;
      });
  AuthorityTimeService service(std::move(ready), [&](std::string* message) {
    ++checks; if (!admitted && message) *message = "operator revoked clock authority";
    return admitted;
  });
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_TRUE(lifecycle.active);
  EXPECT_EQ(probes, 1U); EXPECT_EQ(checks, 2U);
  EXPECT_EQ(error, "operator revoked clock authority");
  EXPECT_EQ(lifecycle.requests, std::vector<bool>({true}));
  EXPECT_TRUE(service.SetActive(false, &error)); EXPECT_FALSE(lifecycle.active);
  EXPECT_EQ(checks, 2U); EXPECT_EQ(lifecycle.requests, std::vector<bool>({true, false}));
  // Recovery to active must remain pending until authority is restored.
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_FALSE(lifecycle.active);
  admitted = true; revoke_during_probe = false;
  EXPECT_TRUE(service.SetActive(true, &error)); EXPECT_TRUE(lifecycle.active);
  EXPECT_EQ(probes, 2U); EXPECT_EQ(checks, 5U);
}
TEST(ActivationAuthority, UnderlyingFailureIsPreservedAndNeverRetried) {
  auto lifecycle = std::make_unique<Lifecycle>(); auto* raw = lifecycle.get();
  raw->acknowledge = false; unsigned checks = 0; std::string error;
  AuthorityTimeService service(std::move(lifecycle), [&](std::string*) { ++checks; return true; });
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_EQ(checks, 1U);
  EXPECT_EQ(raw->requests, std::vector<bool>({true})); EXPECT_TRUE(raw->active);
  EXPECT_EQ(error, "underlying activation failed");
}
TEST(ActivationAuthority, MissingCheckRefusesStartButNeverDisablesExactCleanup) {
  auto lifecycle = std::make_unique<Lifecycle>(); auto* raw = lifecycle.get();
  raw->active = true; std::string error;
  AuthorityTimeService service(std::move(lifecycle), {});
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_TRUE(raw->requests.empty());
  EXPECT_TRUE(service.SetActive(false, &error)); EXPECT_FALSE(raw->active);
  AuthorityTimeService missing(nullptr, {}); bool active = true;
  EXPECT_FALSE(missing.Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_FALSE(missing.Active(nullptr, &error)); EXPECT_FALSE(missing.SetActive(false, &error));
}
TEST(ActivationAuthority, CapturedAuthorityOutlivesCallerAndDestructionDoesNotOperateService) {
  auto authority = std::make_shared<int>(0); std::weak_ptr<int> weak = authority;
  unsigned calls = 0;
  {
    AuthorityTimeService service(std::make_unique<Lifecycle>(),
        [authority, &calls](std::string*) { ++*authority; ++calls; return true; });
    authority.reset(); ASSERT_FALSE(weak.expired()); EXPECT_EQ(*weak.lock(), 0);
    std::string error; EXPECT_TRUE(service.SetActive(true, &error)); EXPECT_EQ(*weak.lock(), 2);
  }
  EXPECT_TRUE(weak.expired()); EXPECT_EQ(calls, 2U);
}
}
}
