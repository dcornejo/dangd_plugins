// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Base-ntpd service ordering, file compensation and recovery retries.
 * Uses real disposable files with injected service outcomes. It never invokes
 * ntpd or changes the host clock; native service acknowledgement is separate.
 */
#include <gtest/gtest.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include <vector>
#include "plugins/ntp/src/freebsd/ntpd_transaction.h"
namespace dang::ntp {
namespace {
unsigned sync_calls = 0;
std::set<unsigned> sync_failures;
int InjectSync(int fd) {
  if (sync_failures.contains(++sync_calls)) {
    errno = EIO;
    return -1;
  }
  return fsync(fd);
}
class Service final : public TimeService {
 public:
  bool active = true;
  bool readable = true;
  unsigned calls = 0;
  std::set<unsigned> failures;
  std::vector<bool> requests;
  std::function<void(bool)> inspect;
  bool Active(bool* value, std::string* error) override {
    if (!readable) {
      *error = "unknown service state";
      return false;
    }
    *value = active;
    return true;
  }
  bool SetActive(bool value, std::string* error) override {
    requests.push_back(value);
    if (inspect) inspect(value);
    active = value;  // A failed acknowledgement deliberately changes state.
    if (failures.contains(++calls)) {
      *error = "injected acknowledgement failure";
      return false;
    }
    return true;
  }
};
class NtpNtpdTransactionTest : public testing::Test {
 protected:
  void SetUp() override {
    char pattern[] = "/tmp/dang-ntpd-transaction-XXXXXX";
    const char* created = mkdtemp(pattern);
    ASSERT_NE(created, nullptr);
    root = created;
    file = root + "/managed.conf";
    Write("old configuration");
    ASSERT_EQ(chmod(file.c_str(), 0640), 0);
    sync_calls = 0;
    sync_failures.clear();
  }
  void TearDown() override { std::filesystem::remove_all(root); }
  void Write(const std::string& text) { std::ofstream(file) << text; }
  std::string Read() {
    std::ifstream in(file);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  }
  std::string root, file, error;
  Service service;
};
TEST_F(NtpNtpdTransactionTest, StopsBeforeReplaceAndRestoresBytesAndMetadata) {
  struct stat original{};
  ASSERT_EQ(stat(file.c_str(), &original), 0);
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error)) << error;
  service.inspect = [&](bool starting) {
    EXPECT_EQ(Read(), starting ? "new configuration" : "old configuration");
  };
  ASSERT_TRUE(transaction.Apply("new configuration", &error)) << error;
  EXPECT_TRUE(transaction.applied());
  service.inspect = {};
  ASSERT_TRUE(transaction.Rollback(&error)) << error;
  EXPECT_EQ(Read(), "old configuration");
  struct stat state{};
  ASSERT_EQ(stat(file.c_str(), &state), 0);
  EXPECT_EQ(state.st_mode & 0777, 0640);
  EXPECT_EQ(state.st_uid, original.st_uid);
  EXPECT_EQ(state.st_gid, original.st_gid);
  EXPECT_TRUE(service.active);
  const auto calls = service.calls;
  EXPECT_TRUE(transaction.Rollback(&error));
  EXPECT_EQ(service.calls, calls);
}
TEST_F(NtpNtpdTransactionTest, StartFailureCompensatesChangedServiceOutcome) {
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error));
  service.failures = {2};
  EXPECT_FALSE(transaction.Apply("new configuration", &error));
  EXPECT_FALSE(transaction.recovery_pending());
  EXPECT_TRUE(service.active);
  EXPECT_EQ(Read(), "old configuration");
  EXPECT_EQ(service.requests, std::vector<bool>({false, true, false, true}));
}
TEST_F(NtpNtpdTransactionTest, StopFailureNeverInstallsNewConfiguration) {
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error));
  service.failures = {1};
  EXPECT_FALSE(transaction.Apply("new configuration", &error));
  EXPECT_EQ(Read(), "old configuration");
  EXPECT_TRUE(service.active);
}
TEST_F(NtpNtpdTransactionTest, FailedRecoveryStopRetainsNewFileUntilRetry) {
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error));
  service.failures = {2, 3};
  EXPECT_FALSE(transaction.Apply("new configuration", &error));
  EXPECT_TRUE(transaction.recovery_pending());
  EXPECT_EQ(Read(), "new configuration");
  ASSERT_TRUE(transaction.Rollback(&error)) << error;
  EXPECT_EQ(Read(), "old configuration");
  EXPECT_TRUE(service.active);
  EXPECT_FALSE(transaction.recovery_pending());
}
TEST_F(NtpNtpdTransactionTest, OutsideEditBlocksRestoreAndRestart) {
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error));
  ASSERT_TRUE(transaction.Apply("new configuration", &error));
  Write("outside edit");
  EXPECT_FALSE(transaction.Rollback(&error));
  EXPECT_TRUE(transaction.recovery_pending());
  EXPECT_FALSE(service.active);
  EXPECT_EQ(Read(), "outside edit");
  Write("new configuration");  // Operator resolves the conflict for retry.
  ASSERT_TRUE(transaction.Rollback(&error)) << error;
  EXPECT_TRUE(service.active);
  EXPECT_EQ(Read(), "old configuration");
}
TEST_F(NtpNtpdTransactionTest, FailedOriginalServiceRestartIsRetryable) {
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error));
  ASSERT_TRUE(transaction.Apply("new configuration", &error));
  service.failures = {4};
  EXPECT_FALSE(transaction.Rollback(&error));
  EXPECT_TRUE(transaction.recovery_pending());
  EXPECT_EQ(Read(), "old configuration");
  ASSERT_TRUE(transaction.Rollback(&error)) << error;
  EXPECT_FALSE(transaction.recovery_pending());
  EXPECT_TRUE(service.active);
}
TEST_F(NtpNtpdTransactionTest, RemovalStaysStoppedUntilRollback) {
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error));
  ASSERT_TRUE(transaction.Apply({}, &error));
  EXPECT_FALSE(std::filesystem::exists(file));
  EXPECT_FALSE(service.active);
  EXPECT_TRUE(transaction.applied());
  ASSERT_TRUE(transaction.Rollback(&error)) << error;
  EXPECT_EQ(Read(), "old configuration");
  EXPECT_TRUE(service.active);
}
TEST_F(NtpNtpdTransactionTest, InitiallyInactiveServiceRemainsInactiveOnRollback) {
  service.active = false;
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error));
  ASSERT_TRUE(transaction.Apply("new configuration", &error));
  ASSERT_TRUE(transaction.Rollback(&error));
  EXPECT_FALSE(service.active);
  EXPECT_EQ(Read(), "old configuration");
}
TEST_F(NtpNtpdTransactionTest, PostRenameDurabilityAndRecoveryFailuresRetainCheckpoint) {
  NtpdTransaction transaction(service, InjectSync);
  ASSERT_TRUE(transaction.Capture(file, &error));
  sync_failures = {2, 3};  // Directory fsync after rename; recovery file fsync.
  EXPECT_FALSE(transaction.Apply("new configuration", &error));
  EXPECT_EQ(Read(), "new configuration");
  EXPECT_TRUE(transaction.recovery_pending());
  EXPECT_FALSE(service.active);
  ASSERT_TRUE(transaction.Rollback(&error)) << error;
  EXPECT_EQ(Read(), "old configuration");
  EXPECT_TRUE(service.active);
}
TEST_F(NtpNtpdTransactionTest, RefusesOutOfOrderReplayAndUncapturedRollback) {
  NtpdTransaction transaction(service);
  EXPECT_FALSE(transaction.Activate(&error));
  EXPECT_FALSE(transaction.Install("new configuration", &error));
  EXPECT_FALSE(transaction.Rollback(&error));
  ASSERT_TRUE(transaction.Capture(file, &error));
  EXPECT_FALSE(transaction.Capture(file, &error));
  ASSERT_TRUE(transaction.Stop(&error));
  EXPECT_FALSE(transaction.Stop(&error));
  ASSERT_TRUE(transaction.Install("new configuration", &error));
  EXPECT_FALSE(transaction.Install("another configuration", &error));
  ASSERT_TRUE(transaction.Activate(&error));
  EXPECT_FALSE(transaction.Activate(&error));
  ASSERT_TRUE(transaction.Rollback(&error));
}
TEST_F(NtpNtpdTransactionTest, UnknownInitialStateNeverCreatesMutationCheckpoint) {
  service.readable = false;
  NtpdTransaction transaction(service);
  EXPECT_FALSE(transaction.Capture(file, &error));
  EXPECT_FALSE(transaction.Apply("new configuration", &error));
  EXPECT_EQ(service.calls, 0U);
  EXPECT_EQ(Read(), "old configuration");
}
TEST_F(NtpNtpdTransactionTest, RollbackRestoresInitiallyAbsentConfiguration) {
  ASSERT_EQ(unlink(file.c_str()), 0);
  service.active = false;
  NtpdTransaction transaction(service);
  ASSERT_TRUE(transaction.Capture(file, &error));
  ASSERT_TRUE(transaction.Apply("new configuration", &error));
  EXPECT_TRUE(std::filesystem::exists(file));
  ASSERT_TRUE(transaction.Rollback(&error)) << error;
  EXPECT_FALSE(std::filesystem::exists(file));
  EXPECT_FALSE(service.active);
}
}  // namespace
}  // namespace dang::ntp
