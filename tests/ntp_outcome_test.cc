// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Outcome bookkeeping with real managed-file transactions and fake lifecycle. */
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unistd.h>
#include "plugins/ntp/src/ntp_outcome.h"
#include "plugins/ntp/src/freebsd/ntpd_action_adapter.h"
namespace dang::ntp {
namespace {
class Service final : public TimeService {
 public:
  bool active = true, refuse_stop = false;
  unsigned calls = 0;
  bool Active(bool* value, std::string*) override { *value = active; return true; }
  bool SetActive(bool value, std::string* error) override {
    ++calls;
    if (!value && refuse_stop) { *error = "injected stop refusal"; return false; }
    active = value; return true;
  }
};
class OutcomeTest : public testing::Test {
 protected:
  void SetUp() override {
    char pattern[] = "/tmp/dang-ntp-outcome-XXXXXX";
    auto* created = mkdtemp(pattern); ASSERT_NE(created, nullptr);
    root = created; file = root + "/managed.conf";
    std::ofstream(file) << "original";
    before.present = true; proposed = before;
    UnicastAssociation peer; peer.address = "127.0.0.2"; peer.type = "uc-server";
    proposed.unicast.push_back(peer);
    actions = PlanChanges(before, proposed); checkpoints.resize(actions.size());
    auto lifecycle = std::make_unique<Service>(); service = lifecycle.get();
    adapter = CreateNtpdActionAdapter({}, std::move(lifecycle), file);
    ASSERT_NE(adapter, nullptr);
  }
  void TearDown() override { adapter.reset(); if (!root.empty()) std::filesystem::remove_all(root); }
  bool Apply(std::size_t i) {
    return adapter->ApplyAction(before, proposed, actions[i], &checkpoints[i], &error, &path);
  }
  bool Undo() {
    state.RollbackStarted();
    for (std::size_t i = actions.size(); i > 0; --i)
      if (!adapter->RollbackAction(before, proposed, actions[i-1], &checkpoints[i-1], &error, &path)) return false;
    return true;
  }
  bool Notify(std::uint32_t outcome, bool validated = true) {
    return state.Acknowledge(outcome, validated, actions, checkpoints, &error, &path);
  }
  std::string Read() { std::ifstream in(file); return {std::istreambuf_iterator<char>(in), {}}; }
  Config before, proposed;
  std::vector<PlannedAction> actions;
  std::vector<AdapterCheckpoint> checkpoints;
  PreparedOutcomeState state;
  std::unique_ptr<NativeAdapter> adapter;
  Service* service = nullptr;
  std::string root, file, error, path;
};
TEST_F(OutcomeTest, FullyAcknowledgedAcceptanceDoesNotStopServiceOrChangeFiles) {
  for (std::size_t i = 0; i < actions.size(); ++i) ASSERT_TRUE(Apply(i)) << error;
  const auto image = Read(); const auto calls = service->calls;
  ASSERT_TRUE(Notify(DANG_PREPARED_ACCEPTED_V1));
  ASSERT_TRUE(Notify(DANG_PREPARED_ACCEPTED_V1));
  EXPECT_EQ(service->calls, calls); EXPECT_EQ(Read(), image); EXPECT_TRUE(service->active);
  EXPECT_FALSE(state.CanApply()); EXPECT_FALSE(state.CanRollback());
  EXPECT_FALSE(Notify(DANG_PREPARED_ABORTED_V1));
}
TEST_F(OutcomeTest, PartialAcceptanceIsRefusedAndDecisionCannotChange) {
  ASSERT_TRUE(Apply(0));
  const auto calls = service->calls;
  EXPECT_FALSE(Notify(DANG_PREPARED_ACCEPTED_V1));
  EXPECT_NE(error.find("every native action"), std::string::npos);
  EXPECT_FALSE(Notify(DANG_PREPARED_ABORTED_V1));
  EXPECT_EQ(service->calls, calls); EXPECT_EQ(Read(), "original");
  EXPECT_FALSE(state.CanApply()); EXPECT_FALSE(state.CanRollback());
}
TEST_F(OutcomeTest, FailedCompensationCannotBecomeAcceptance) {
  for (std::size_t i = 0; i < actions.size(); ++i) ASSERT_TRUE(Apply(i));
  service->refuse_stop = true;
  EXPECT_FALSE(Undo());
  EXPECT_FALSE(Notify(DANG_PREPARED_ACCEPTED_V1));
  EXPECT_NE(error.find("compensation attempt"), std::string::npos);
}
TEST_F(OutcomeTest, RecoveryRefusalRetainsStateUntilExplicitNativeCompensation) {
  for (std::size_t i = 0; i < actions.size(); ++i) ASSERT_TRUE(Apply(i));
  const auto calls = service->calls; const auto image = Read();
  EXPECT_FALSE(Notify(DANG_PREPARED_RECOVERY_REQUIRED_V1));
  EXPECT_NE(error.find("no registered recovery owner"), std::string::npos);
  EXPECT_EQ(service->calls, calls); EXPECT_EQ(Read(), image);
  ASSERT_TRUE(state.CanRollback()); ASSERT_TRUE(Undo()) << error;
  const auto restored_calls = service->calls;
  ASSERT_TRUE(Notify(DANG_PREPARED_RECOVERY_REQUIRED_V1));
  EXPECT_EQ(service->calls, restored_calls); EXPECT_EQ(Read(), "original");
  EXPECT_FALSE(state.CanRollback()); EXPECT_FALSE(Notify(DANG_PREPARED_ABORTED_V1));
}
TEST_F(OutcomeTest, UnusedAbortNeedsNoValidationAndPerformsNoNativeWork) {
  ASSERT_TRUE(Notify(DANG_PREPARED_ABORTED_V1, false));
  ASSERT_TRUE(Notify(DANG_PREPARED_ABORTED_V1, false));
  EXPECT_EQ(service->calls, 0U); EXPECT_EQ(Read(), "original");
  EXPECT_FALSE(state.CanApply()); EXPECT_FALSE(state.CanRollback());
}
TEST_F(OutcomeTest, InvalidOutcomesMissingCheckpointsAndNoopValidationFailClosed) {
  EXPECT_FALSE(Notify(0)); EXPECT_TRUE(state.CanApply());
  EXPECT_FALSE(Notify(100)); EXPECT_TRUE(state.CanApply());
  PreparedOutcomeState missing;
  EXPECT_FALSE(missing.Acknowledge(DANG_PREPARED_ACCEPTED_V1, true, actions, {}, &error, &path));
  PreparedOutcomeState foreign;
  checkpoints[0].action_id = "foreign";
  EXPECT_FALSE(foreign.Acknowledge(DANG_PREPARED_ABORTED_V1, false, actions, checkpoints, &error, &path));
  PreparedOutcomeState noop;
  EXPECT_FALSE(noop.Acknowledge(DANG_PREPARED_ACCEPTED_V1, false, {}, {}, &error, &path));
  EXPECT_TRUE(noop.Acknowledge(DANG_PREPARED_ACCEPTED_V1, true, {}, {}, &error, &path));
}
}  // namespace
}  // namespace dang::ntp
