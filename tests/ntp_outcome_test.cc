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
#include "plugins/ntp/src/freebsd/ntpd_context.h"
namespace dang::ntp {
namespace {
class Service final : public TimeService {
 public:
  bool active = true, refuse_stop = false, readable = true;
  unsigned calls = 0;
  bool Active(bool* value, std::string* error) override {
    if (!readable) { *error = "injected activity read failure"; return false; }
    *value = active; return true;
  }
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
    return state.Acknowledge(outcome, validated, actions, checkpoints, &error, &path, adapter.get());
  }
  void UsePersistentOwner() {
    adapter.reset();
    auto lifecycle = std::make_unique<Service>(); service = lifecycle.get();
    owner = std::make_shared<NtpdDeploymentContext>(std::move(lifecycle), file);
    adapter = CreateNtpdContextAdapter(owner, before, proposed, &error, &path);
    ASSERT_NE(adapter, nullptr);
  }
  std::string Read() { std::ifstream in(file); return {std::istreambuf_iterator<char>(in), {}}; }
  Config before, proposed;
  std::vector<PlannedAction> actions;
  std::vector<AdapterCheckpoint> checkpoints;
  PreparedOutcomeState state;
  std::unique_ptr<NativeAdapter> adapter;
  std::shared_ptr<NtpdDeploymentContext> owner;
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
TEST_F(OutcomeTest, PersistentAdapterAcceptanceReleasesLeaseNotDaemon) {
  UsePersistentOwner(); ASSERT_NE(adapter, nullptr);
  for (std::size_t i = 0; i < actions.size(); ++i) ASSERT_TRUE(Apply(i)) << error;
  const auto image = Read(); const auto calls = service->calls;
  ASSERT_TRUE(Notify(DANG_PREPARED_ACCEPTED_V1));
  ASSERT_TRUE(Notify(DANG_PREPARED_ACCEPTED_V1));
  adapter.reset(); EXPECT_EQ(Read(), image); EXPECT_EQ(service->calls, calls);
  bool active = false; ASSERT_TRUE(owner->ObserveActive(&active, &error)); EXPECT_TRUE(active);
  auto next = owner->Prepare(proposed, before, &error, &path); ASSERT_NE(next, nullptr);
  next.reset(); ASSERT_TRUE(owner->Shutdown(&error));
}
TEST_F(OutcomeTest, PersistentAdapterRecoveryOutcomeSurvivesPreparedRelease) {
  UsePersistentOwner(); ASSERT_NE(adapter, nullptr);
  for (std::size_t i = 0; i < actions.size(); ++i) ASSERT_TRUE(Apply(i)) << error;
  service->refuse_stop = true; EXPECT_FALSE(Undo());
  const auto image = Read(); const auto calls = service->calls;
  const auto identity = checkpoints.back().action_id;
  checkpoints.back().action_id = "foreign-action";
  EXPECT_FALSE(Notify(DANG_PREPARED_RECOVERY_REQUIRED_V1));
  EXPECT_FALSE(owner->recovery_pending());  // No transfer before full identity validation.
  checkpoints.back().action_id = identity;
  ASSERT_TRUE(Notify(DANG_PREPARED_RECOVERY_REQUIRED_V1)) << error;
  EXPECT_TRUE(Notify(DANG_PREPARED_RECOVERY_REQUIRED_V1));
  EXPECT_FALSE(Notify(DANG_PREPARED_ABORTED_V1));
  adapter.reset(); checkpoints.clear();
  EXPECT_EQ(Read(), image); EXPECT_EQ(service->calls, calls);
  EXPECT_TRUE(owner->recovery_pending()); EXPECT_FALSE(owner->Shutdown(&error));
  EXPECT_EQ(owner->Prepare(before, proposed, &error, &path), nullptr);
  EXPECT_FALSE(owner->Recover(&error, &path));
  service->refuse_stop = false;
  ASSERT_TRUE(owner->Recover(&error, &path)) << error;
  EXPECT_EQ(Read(), "original"); EXPECT_TRUE(service->active);
  ASSERT_TRUE(owner->Shutdown(&error));
}
TEST_F(OutcomeTest, PersistentAdapterCompensationAndBindingGuards) {
  UsePersistentOwner(); ASSERT_NE(adapter, nullptr);
  ASSERT_TRUE(Apply(0));
  EXPECT_FALSE(Apply(0));  // Duplicate forward action is not silently replayed.
  AdapterCheckpoint foreign = checkpoints[0];
  EXPECT_FALSE(adapter->RollbackAction(before, proposed, actions[0], &foreign, &error, &path));
  ASSERT_TRUE(Undo()) << error;
  const auto calls = service->calls;
  ASSERT_TRUE(Notify(DANG_PREPARED_ABORTED_V1)); adapter.reset();
  EXPECT_FALSE(owner->recovery_pending()); EXPECT_EQ(service->calls, calls);
  EXPECT_EQ(Read(), "original");
  auto unused = CreateNtpdContextAdapter(owner, before, proposed, &error, &path);
  ASSERT_NE(unused, nullptr);
  PreparedOutcomeState unused_outcome;
  std::vector<AdapterCheckpoint> empty(actions.size());
  ASSERT_TRUE(unused_outcome.Acknowledge(DANG_PREPARED_ABORTED_V1, false,
      actions, empty, &error, &path, unused.get()));
  unused.reset(); EXPECT_FALSE(owner->recovery_pending());
  EXPECT_EQ(service->calls, calls);
  auto capture = CreateNtpdContextAdapter(owner, before, proposed, &error, &path);
  ASSERT_NE(capture, nullptr); service->readable = false;
  std::vector<AdapterCheckpoint> attempted(actions.size());
  EXPECT_FALSE(capture->ApplyAction(before, proposed, actions[0], &attempted[0], &error, &path));
  // Even a failed, nonmutating capture must release its internal attempted
  // record explicitly; an empty acknowledgement is not proof of lease release.
  ASSERT_TRUE(capture->RollbackAction(before, proposed, actions[0], &attempted[0], &error, &path));
  PreparedOutcomeState capture_outcome; capture_outcome.RollbackStarted();
  ASSERT_TRUE(capture_outcome.Acknowledge(DANG_PREPARED_ABORTED_V1, false,
      actions, attempted, &error, &path, capture.get()));
  capture.reset(); EXPECT_FALSE(owner->recovery_pending()); EXPECT_EQ(service->calls, calls);
  service->readable = true; ASSERT_TRUE(owner->Shutdown(&error));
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
