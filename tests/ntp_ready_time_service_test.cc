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
}  // namespace
}  // namespace dang::ntp
