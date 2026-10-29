// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Readiness/lifecycle composition and real scratch-file compensation. */
#include <gtest/gtest.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include "plugins/ntp/src/ready_time_service.h"
#include "plugins/ntp/src/authority_time_service.h"
#include "plugins/ntp/src/freebsd/ntpd_transaction.h"
namespace dang::ntp {
namespace {
using namespace std::chrono_literals;
class Lifecycle : public TimeService {
 public:
  bool active = true, readable = true, acknowledgement = true, ignore = false;
  unsigned observations = 0;
  std::vector<bool> requests;
  bool Active(bool* value, std::string* error) override {
    ++observations;
    if (!readable) { if (error) *error = "unknown lifecycle"; return false; }
    *value = active;
    return true;
  }
  bool SetActive(bool value, std::string* error) override {
    requests.push_back(value);
    if (!ignore) active = value;
    if (!acknowledgement && error) *error = "lifecycle acknowledgement failed";
    return acknowledgement;
  }
};
class ReadyServiceTest : public testing::Test {
 protected:
  ReadyTimeService::Probe Probe() {
    return [this](const std::string& address, std::uint16_t port,
        std::chrono::milliseconds timeout, NtpReadiness* result, std::string* probe_error) {
      EXPECT_EQ(address, "::1"); EXPECT_EQ(port, 1123); EXPECT_EQ(timeout, 20ms);
      ++probes;
      if (exit_during_probe) lifecycle.active = false;
      if (fail_next_probe || always_fail_probe) {
        fail_next_probe = false;
        if (probe_error) *probe_error = "injected readiness failure";
        return false;
      }
      *result = {3, 16, false};  // Deliberately responding but unsynchronized.
      return true;
    };
  }
  Lifecycle lifecycle;
  unsigned probes = 0;
  bool fail_next_probe = false, exit_during_probe = false, always_fail_probe = false;
  std::string error;
};
TEST_F(ReadyServiceTest, ActivityAndStopDoNotRequireReadiness) {
  ReadyTimeService service(lifecycle, "::1", 1123, 20ms, Probe());
  bool active = false;
  ASSERT_TRUE(service.Active(&active, &error)); EXPECT_TRUE(active);
  ASSERT_TRUE(service.SetActive(false, &error));
  EXPECT_FALSE(lifecycle.active); EXPECT_EQ(probes, 0U);
}
TEST_F(ReadyServiceTest, UnsynchronizedResponseAcknowledgesStartedService) {
  ReadyTimeService service(lifecycle, "::1", 1123, 20ms, Probe());
  EXPECT_TRUE(service.SetActive(true, &error));
  EXPECT_EQ(probes, 1U); EXPECT_EQ(lifecycle.observations, 2U);
}
TEST_F(ReadyServiceTest, ProbeFailureLeavesLifecycleForExplicitCompensation) {
  ReadyTimeService service(lifecycle, "::1", 1123, 20ms, Probe());
  fail_next_probe = true;
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_TRUE(lifecycle.active);
  EXPECT_EQ(lifecycle.requests, std::vector<bool>({true}));
  EXPECT_EQ(error, "injected readiness failure");
  ASSERT_TRUE(service.SetActive(false, &error)); EXPECT_EQ(probes, 1U);
}
TEST_F(ReadyServiceTest, LifecycleFailureNeverProbesOrRetries) {
  ReadyTimeService service(lifecycle, "::1", 1123, 20ms, Probe());
  lifecycle.acknowledgement = false;
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_EQ(probes, 0U);
  EXPECT_EQ(lifecycle.requests.size(), 1U);
  lifecycle.acknowledgement = true; lifecycle.readable = false;
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_EQ(probes, 0U);
}
TEST_F(ReadyServiceTest, MismatchAndExitDuringProbeAreNotAcknowledged) {
  ReadyTimeService service(lifecycle, "::1", 1123, 20ms, Probe());
  lifecycle.ignore = true;
  EXPECT_FALSE(service.SetActive(false, &error)); EXPECT_EQ(probes, 0U);
  lifecycle.ignore = false; exit_during_probe = true;
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_EQ(probes, 1U);
  EXPECT_EQ(error, "time service exited during readiness");
}
TEST_F(ReadyServiceTest, InvalidPolicyRefusesBeforeLifecycleMutation) {
  for (const auto* address : {"localhost", "192.0.2.1"}) {
    ReadyTimeService service(lifecycle, address, 1123, 20ms, Probe());
    EXPECT_FALSE(service.SetActive(true, &error));
  }
  ReadyTimeService missing(lifecycle, "::1", 1123, 20ms, {});
  EXPECT_FALSE(missing.SetActive(false, &error));
  ReadyTimeService invalid(lifecycle, "::1", 0, 0ms, Probe());
  bool active = true;
  EXPECT_FALSE(invalid.Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_TRUE(lifecycle.requests.empty()); EXPECT_EQ(lifecycle.observations, 0U);
}
TEST_F(ReadyServiceTest, FailedActivationRestoresFileAndOriginalActivity) {
  char pattern[] = "/tmp/dang-ready-transaction-XXXXXX";
  const char* created = mkdtemp(pattern);
  ASSERT_NE(created, nullptr);
  const std::string root(created), path = root + "/ntp.conf";
  struct Cleanup { std::string path; ~Cleanup() { std::filesystem::remove_all(path); } } cleanup{root};
  std::ofstream(path) << "original image";
  ReadyTimeService service(lifecycle, "::1", 1123, 20ms, Probe());
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(path, &error));
  fail_next_probe = true;
  EXPECT_FALSE(transaction.Apply("changed image", &error));
  EXPECT_FALSE(transaction.recovery_pending()); EXPECT_TRUE(lifecycle.active);
  EXPECT_EQ(lifecycle.requests, std::vector<bool>({false, true, false, true}));
  EXPECT_EQ(probes, 2U);
  std::ifstream input(path);
  EXPECT_EQ(std::string(std::istreambuf_iterator<char>(input), {}), "original image");
}
TEST_F(ReadyServiceTest, FailedRestorationReadinessRetainsRetryableCheckpoint) {
  char pattern[] = "/tmp/dang-ready-recovery-XXXXXX";
  const char* created = mkdtemp(pattern);
  ASSERT_NE(created, nullptr);
  const std::string root(created), path = root + "/ntp.conf";
  struct Cleanup { std::string path; ~Cleanup() { std::filesystem::remove_all(path); } } cleanup{root};
  std::ofstream(path) << "original image";
  ReadyTimeService service(lifecycle, "::1", 1123, 20ms, Probe());
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(path, &error));
  always_fail_probe = true;
  EXPECT_FALSE(transaction.Apply("changed image", &error));
  EXPECT_TRUE(transaction.recovery_pending());
  EXPECT_TRUE(lifecycle.active);  // Failure is not proof that the daemon stopped.
  EXPECT_NE(error.find("ntpd compensation failed"), std::string::npos);
  std::ifstream input(path);
  EXPECT_EQ(std::string(std::istreambuf_iterator<char>(input), {}), "original image");
  always_fail_probe = false;
  ASSERT_TRUE(transaction.Rollback(&error)) << error;
  EXPECT_FALSE(transaction.recovery_pending()); EXPECT_TRUE(lifecycle.active);
  EXPECT_EQ(lifecycle.requests, std::vector<bool>({false, true, false, true, false, true}));
}
struct OwnedState {
  bool active = false, admitted = true;
  unsigned destructions = 0;
  std::vector<std::string> events;
};
class OwnedLifecycle final : public TimeService {
 public:
  explicit OwnedLifecycle(std::shared_ptr<OwnedState> state) : state_(std::move(state)) {}
  ~OwnedLifecycle() override { ++state_->destructions; }
  bool Active(bool* active, std::string*) override {
    state_->events.push_back("observe"); *active = state_->active; return true;
  }
  bool SetActive(bool active, std::string*) override {
    state_->events.push_back(active ? "start" : "stop"); state_->active = active; return true;
  }
 private:
  std::shared_ptr<OwnedState> state_;
};
TEST(OwnedReadyService, InvalidPolicyOrMissingDependenciesNeverInvokeOperations) {
  auto state = std::make_shared<OwnedState>(); std::string error;
  ReadyTimeService::Probe probe = [&](const auto&, auto, auto, auto*, auto*) {
    state->events.push_back("probe"); return true;
  };
  for (unsigned variation = 0; variation < 5; ++variation) {
    TimeReadinessPolicy policy{"127.0.0.1", 123, 20ms};
    if (variation == 0) policy.address = "localhost";
    if (variation == 1) policy.address = "192.0.2.1";
    if (variation == 2) policy.port = 0;
    if (variation == 3) policy.timeout = 0ms;
    if (variation == 4) policy.timeout = 30001ms;
    EXPECT_FALSE(ValidateTimeReadinessPolicy(policy, &error));
    EXPECT_EQ(CreateReadyTimeService(std::make_unique<OwnedLifecycle>(state), policy, probe, &error), nullptr);
  }
  EXPECT_EQ(CreateReadyTimeService(nullptr, {"::1", 123, 20ms}, probe, &error), nullptr);
  EXPECT_EQ(CreateReadyTimeService(std::make_unique<OwnedLifecycle>(state), {"::1", 123, 20ms}, {}, &error), nullptr);
  EXPECT_TRUE(state->events.empty()); EXPECT_EQ(state->destructions, 6U);
}
TEST(OwnedReadyService, FreezesPolicyRetainsProbeAndNeverPerformsDestructorIo) {
  auto state = std::make_shared<OwnedState>(); auto dependency = std::make_shared<int>(1);
  std::weak_ptr<int> retained = dependency; std::string error;
  TimeReadinessPolicy policy{"::1", 1123, 20ms};
  auto service = CreateReadyTimeService(std::make_unique<OwnedLifecycle>(state), policy,
      [state, dependency](const std::string& address, std::uint16_t port, auto timeout,
          NtpReadiness* reply, std::string*) {
        EXPECT_EQ(*dependency, 1); EXPECT_EQ(address, "::1"); EXPECT_EQ(port, 1123); EXPECT_EQ(timeout, 20ms);
        state->events.push_back("probe"); *reply = {3, 16, false}; return true;
      }, &error);
  ASSERT_NE(service, nullptr); EXPECT_TRUE(state->events.empty());
  dependency.reset(); EXPECT_FALSE(retained.expired());
  policy.address = "remote"; policy.port = 0; policy.timeout = 0ms;
  EXPECT_TRUE(service->SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_EQ(state->events, (std::vector<std::string>{"start", "observe", "probe", "observe"}));
  const auto events = state->events;
  service.reset(); EXPECT_EQ(state->events, events); EXPECT_TRUE(state->active);
  EXPECT_EQ(state->destructions, 1U); EXPECT_TRUE(retained.expired());
}
TEST(OwnedReadyService, OuterAuthorityRechecksAfterProbeAndLeavesExplicitCompensation) {
  auto state = std::make_shared<OwnedState>(); std::string error;
  auto ready = CreateReadyTimeService(std::make_unique<OwnedLifecycle>(state), {"127.0.0.1", 123, 20ms},
      [state](const auto&, auto, auto, NtpReadiness* reply, auto*) {
        state->events.push_back("probe"); state->admitted = false; *reply = {3, 16, false}; return true;
      }, &error);
  ASSERT_NE(ready, nullptr);
  AuthorityTimeService service(std::move(ready), [state](std::string* diagnostic) {
    state->events.push_back("admit");
    if (!state->admitted && diagnostic) *diagnostic = "authority revoked during probe";
    return state->admitted;
  });
  EXPECT_TRUE(state->events.empty());
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_EQ(error, "authority revoked during probe");
  EXPECT_EQ(state->events, (std::vector<std::string>{"admit", "start", "observe", "probe", "observe", "admit"}));
  state->events.clear();
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_EQ(state->events, std::vector<std::string>{"admit"});
  state->events.clear();
  bool active = false; EXPECT_TRUE(service.Active(&active, &error)); EXPECT_TRUE(active);
  EXPECT_TRUE(service.SetActive(false, &error)); EXPECT_FALSE(state->active);
  EXPECT_EQ(state->events, (std::vector<std::string>{"observe", "stop", "observe"}));
}
TEST(OwnedReadyService, ProbeFailurePreservesDiagnosticWithoutPostAdmissionOrImplicitStop) {
  auto state = std::make_shared<OwnedState>(); std::string error;
  auto ready = CreateReadyTimeService(std::make_unique<OwnedLifecycle>(state), {"127.0.0.1", 123, 20ms},
      [state](const auto&, auto, auto, auto*, std::string* diagnostic) {
        state->events.push_back("probe"); if (diagnostic) *diagnostic = "owned endpoint lost"; return false;
      }, &error);
  ASSERT_NE(ready, nullptr);
  AuthorityTimeService service(std::move(ready), [state](std::string*) {
    state->events.push_back("admit"); return true;
  });
  EXPECT_FALSE(service.SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_EQ(error, "owned endpoint lost");
  EXPECT_EQ(state->events, (std::vector<std::string>{"admit", "start", "observe", "probe"}));
  state->events.clear();
  EXPECT_TRUE(service.SetActive(false, &error)); EXPECT_FALSE(state->active);
  EXPECT_EQ(state->events, (std::vector<std::string>{"stop", "observe"}));
}
}  // namespace
}  // namespace dang::ntp
