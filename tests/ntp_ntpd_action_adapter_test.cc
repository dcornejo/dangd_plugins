// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Ordered native action binding and recovery using injected lifecycle. */
#include <gtest/gtest.h>
#include <sys/stat.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <algorithm>
#include "plugins/ntp/src/freebsd/ntpd_action_adapter.h"
namespace dang::ntp {
namespace {
class Lifecycle : public TimeService {
 public:
  bool active = true, readable = true;
  unsigned calls = 0;
  std::set<unsigned> failures;
  bool Active(bool* value, std::string* error) override {
    if (!readable) { *error = "unknown lifecycle"; return false; }
    *value = active; return true;
  }
  bool SetActive(bool value, std::string* error) override {
    active = value;
    if (failures.contains(++calls)) { *error = "injected lifecycle failure"; return false; }
    return true;
  }
};
class NtpdActionTest : public testing::Test {
 protected:
  void SetUp() override {
    char pattern[] = "/tmp/dang-ntpd-actions-XXXXXX";
    const char* created = mkdtemp(pattern); ASSERT_NE(created, nullptr);
    root = created; file = root + "/managed.conf";
    std::ofstream(file) << "original file";
    ASSERT_EQ(chmod(file.c_str(), 0640), 0);
    before.present = true; proposed = before;
    UnicastAssociation peer; peer.address = "127.0.0.2"; peer.type = "uc-server";
    proposed.unicast.push_back(peer);
    plan = PlanChanges(before, proposed); ASSERT_GE(plan.size(), 3U);
    checkpoints.resize(plan.size());
    auto owned = std::make_unique<Lifecycle>(); service = owned.get();
    adapter = CreateNtpdActionAdapter({}, std::move(owned), file);
  }
  void TearDown() override { adapter.reset(); if (!root.empty()) std::filesystem::remove_all(root); }
  bool Apply(std::size_t i) { return adapter->ApplyAction(before, proposed, plan[i], &checkpoints[i], &error, &path); }
  bool Undo(std::size_t i) { return adapter->RollbackAction(before, proposed, plan[i], &checkpoints[i], &error, &path); }
  std::string Read() { std::ifstream in(file); return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()}; }
  std::string root, file, error, path;
  Config before, proposed;
  std::vector<PlannedAction> plan;
  std::vector<AdapterCheckpoint> checkpoints;
  Lifecycle* service = nullptr;
  std::unique_ptr<NativeAdapter> adapter;
};
TEST_F(NtpdActionTest, OrderedApplyAndOwnedReverseIdempotentRollback) {
  for (std::size_t i = 1; i < plan.size(); ++i)
    EXPECT_NE(std::find(plan[i].dependencies.begin(), plan[i].dependencies.end(), plan[i-1].id),
              plan[i].dependencies.end());
  EXPECT_FALSE(Apply(plan.size()-1)); EXPECT_EQ(service->calls, 0U);
  ASSERT_TRUE(Apply(0)); EXPECT_FALSE(service->active); EXPECT_EQ(Read(), "original file");
  EXPECT_FALSE(Apply(0));
  for (std::size_t i = 1; i < plan.size(); ++i) ASSERT_TRUE(Apply(i)) << error;
  EXPECT_TRUE(service->active); EXPECT_NE(Read(), "original file");
  EXPECT_FALSE(Undo(0));
  auto copied = checkpoints.back();
  EXPECT_FALSE(adapter->RollbackAction(before, proposed, plan.back(), &copied, &error, &path));
  ASSERT_TRUE(Undo(plan.size()-1)) << error;
  EXPECT_EQ(Read(), "original file"); EXPECT_TRUE(service->active);
  const auto calls = service->calls;
  ASSERT_TRUE(Undo(plan.size()-1)); EXPECT_EQ(service->calls, calls);
  for (std::size_t i = plan.size()-1; i > 0; --i) ASSERT_TRUE(Undo(i-1)) << error;
  EXPECT_EQ(service->calls, calls); EXPECT_FALSE(Apply(0));
}
TEST_F(NtpdActionTest, FrozenImagesRefuseChangedProposalBeforeMutation) {
  ASSERT_TRUE(Apply(0));
  Config modified = proposed; modified.unicast[0].common.minpoll = 7;
  const auto changed_plan = PlanChanges(before, modified);
  const auto calls = service->calls;
  EXPECT_FALSE(adapter->ApplyAction(before, modified, changed_plan[1], &checkpoints[1], &error, &path));
  EXPECT_EQ(service->calls, calls); EXPECT_EQ(Read(), "original file");
  ASSERT_TRUE(Undo(0)); EXPECT_TRUE(service->active);
}
TEST_F(NtpdActionTest, FailedActionAndRecoveryRemainBoundAndRetryable) {
  for (std::size_t i = 0; i+1 < plan.size(); ++i) ASSERT_TRUE(Apply(i)) << error;
  service->failures = {2,3};  // Failed start, then failed compensation stop.
  EXPECT_FALSE(Apply(plan.size()-1)); EXPECT_FALSE(checkpoints.back().applied);
  EXPECT_NE(Read(), "original file");
  ASSERT_TRUE(Undo(plan.size()-1)) << error;
  EXPECT_EQ(Read(), "original file"); EXPECT_TRUE(service->active);
  for (std::size_t i = plan.size()-1; i > 0; --i) ASSERT_TRUE(Undo(i-1)) << error;
}
TEST_F(NtpdActionTest, FailedCaptureHasRecognizedNonmutatingUndo) {
  service->readable = false;
  EXPECT_FALSE(Apply(0)); EXPECT_EQ(service->calls, 0U);
  ASSERT_TRUE(Undo(0)); EXPECT_EQ(service->calls, 0U);
  EXPECT_EQ(Read(), "original file");
}
TEST_F(NtpdActionTest, RemovalAndClosedOperationalGate) {
  proposed = {}; plan = PlanChanges(before, proposed); checkpoints = std::vector<AdapterCheckpoint>(plan.size());
  for (std::size_t i = 0; i < plan.size(); ++i) ASSERT_TRUE(Apply(i)) << error;
  EXPECT_FALSE(service->active); EXPECT_FALSE(std::filesystem::exists(file));
  for (std::size_t i = plan.size(); i > 0; --i) ASSERT_TRUE(Undo(i-1)) << error;
  EXPECT_TRUE(service->active); EXPECT_EQ(Read(), "original file");
  std::string xml;
  EXPECT_FALSE(adapter->OperationalXml(&xml, &error, &path)); EXPECT_TRUE(xml.empty());
  EXPECT_EQ(path, "/ietf-ntp:ntp/clock-state");
  EXPECT_EQ(CreateNtpdActionAdapter({}, nullptr, file), nullptr);
  EXPECT_EQ(CreateNtpdActionAdapter({}, std::make_unique<Lifecycle>(), file,
                                   std::string("bad\0prefix", 10)), nullptr);
  EXPECT_EQ(CreateNtpdActionAdapter({}, std::make_unique<Lifecycle>(),
                                   file + std::string("\0unsafe", 7)), nullptr);
}
}  // namespace
}  // namespace dang::ntp
