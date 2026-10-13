// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Deployment lifetime and abandoned-checkpoint recovery regression. */
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unistd.h>
#include "plugins/ntp/src/freebsd/ntpd_context.h"
namespace dang::ntp {
namespace {
class Service final : public TimeService {
 public:
  bool active = true, readable = true, refuse_stop = false;
  unsigned mutations = 0;
  bool Active(bool* output, std::string* error) override {
    if (!readable) { *error = "unknown activity"; return false; }
    *output = active; return true;
  }
  bool SetActive(bool target, std::string* error) override {
    ++mutations;
    if (!target && refuse_stop) { *error = "stop refused"; return false; }
    active = target; return true;
  }
};
class ContextTest : public testing::Test {
 protected:
  void SetUp() override {
    char pattern[] = "/tmp/dang-ntpd-context-XXXXXX";
    auto* created = mkdtemp(pattern); ASSERT_NE(created, nullptr);
    root = created; file = root + "/managed.conf";
    std::ofstream(file) << "original";
    before.present = true; proposed = before;
    UnicastAssociation peer; peer.address = "127.0.0.2"; peer.type = "uc-server";
    proposed.unicast.push_back(peer);
    auto owned = std::make_unique<Service>(); service = owned.get();
    context = std::make_unique<NtpdDeploymentContext>(std::move(owned), file);
  }
  void TearDown() override { context.reset(); if (!root.empty()) std::filesystem::remove_all(root); }
  std::string Read() { std::ifstream in(file); return {std::istreambuf_iterator<char>(in), {}}; }
  std::string root, file, error, path;
  Config before, proposed;
  Service* service = nullptr;
  std::unique_ptr<NtpdDeploymentContext> context;
};
TEST_F(ContextTest, ExclusiveLeaseAndCompletionPreserveDeploymentLifetime) {
  auto lease = context->Prepare(before, proposed, &error, &path); ASSERT_NE(lease, nullptr);
  EXPECT_FALSE(lease->Complete(&error));
  EXPECT_EQ(context->Prepare(before, proposed, &error, &path), nullptr);
  bool active = true;
  EXPECT_FALSE(context->ObserveActive(&active, &error)); EXPECT_FALSE(active);
  EXPECT_FALSE(context->Shutdown(&error)); EXPECT_FALSE(context->Recover(&error, &path));
  for (const auto& action : lease->actions()) { (void)action; ASSERT_TRUE(lease->ApplyNext(&error, &path)) << error; }
  ASSERT_TRUE(lease->Complete(&error)); EXPECT_FALSE(lease->actions().empty());
  EXPECT_FALSE(lease->ApplyNext(&error, &path)); EXPECT_TRUE(lease->Rollback(&error, &path));
  lease.reset(); EXPECT_TRUE(service->active);
  ASSERT_TRUE(context->ObserveActive(&active, &error)); EXPECT_TRUE(active);
  auto next = context->Prepare(proposed, before, &error, &path); ASSERT_NE(next, nullptr);
  next.reset(); EXPECT_FALSE(context->recovery_pending());
  ASSERT_TRUE(context->Shutdown(&error)); EXPECT_FALSE(service->active);
}
TEST_F(ContextTest, UnusedAndNoopLeasesDoNotRequireRecovery) {
  auto lease = context->Prepare(before, proposed, &error, &path); ASSERT_NE(lease, nullptr);
  lease.reset(); EXPECT_FALSE(context->recovery_pending()); EXPECT_EQ(service->mutations, 0U);
  lease = context->Prepare(before, before, &error, &path); ASSERT_NE(lease, nullptr);
  EXPECT_TRUE(lease->actions().empty()); ASSERT_TRUE(lease->Complete(&error));
  EXPECT_EQ(service->mutations, 0U); EXPECT_EQ(Read(), "original");
}
TEST_F(ContextTest, DroppedMutatedLeaseRetainsFileAndRetryableRecovery) {
  auto lease = context->Prepare(before, proposed, &error, &path); ASSERT_NE(lease, nullptr);
  for (const auto& action : lease->actions()) { (void)action; ASSERT_TRUE(lease->ApplyNext(&error, &path)) << error; }
  EXPECT_NE(Read(), "original"); lease.reset(); EXPECT_TRUE(context->recovery_pending());
  EXPECT_EQ(context->Prepare(before, proposed, &error, &path), nullptr);
  bool active = true;
  EXPECT_FALSE(context->ObserveActive(&active, &error)); EXPECT_FALSE(context->Shutdown(&error));
  service->refuse_stop = true;
  EXPECT_FALSE(context->Recover(&error, &path)); EXPECT_TRUE(context->recovery_pending());
  EXPECT_NE(Read(), "original");
  service->refuse_stop = false;
  ASSERT_TRUE(context->Recover(&error, &path)) << error;
  EXPECT_FALSE(context->recovery_pending()); EXPECT_EQ(Read(), "original"); EXPECT_TRUE(service->active);
  const auto count = service->mutations;
  EXPECT_TRUE(context->Recover(&error, &path)); EXPECT_EQ(service->mutations, count);
}
TEST_F(ContextTest, FailedCaptureCanBeReleasedAndRecoveredWithoutMutation) {
  auto lease = context->Prepare(before, proposed, &error, &path); ASSERT_NE(lease, nullptr);
  service->readable = false;
  EXPECT_FALSE(lease->ApplyNext(&error, &path)); EXPECT_FALSE(lease->Complete(&error));
  lease.reset(); EXPECT_TRUE(context->recovery_pending());
  ASSERT_TRUE(context->Recover(&error, &path)); EXPECT_FALSE(context->recovery_pending());
  EXPECT_EQ(service->mutations, 0U); EXPECT_EQ(Read(), "original");
}
TEST_F(ContextTest, PartialApplyRollbackReleasesAndInvalidPolicyFailsClosed) {
  auto lease = context->Prepare(before, proposed, &error, &path); ASSERT_NE(lease, nullptr);
  ASSERT_TRUE(lease->ApplyNext(&error, &path)); EXPECT_FALSE(service->active);
  ASSERT_TRUE(lease->Rollback(&error, &path)); EXPECT_TRUE(service->active);
  EXPECT_FALSE(context->recovery_pending()); EXPECT_EQ(Read(), "original");
  lease = context->Prepare(before, proposed, &error, &path); ASSERT_NE(lease, nullptr);
  for (const auto& action : lease->actions()) { (void)action; ASSERT_TRUE(lease->ApplyNext(&error, &path)); }
  service->refuse_stop = true;
  EXPECT_FALSE(lease->Rollback(&error, &path));
  // A rollback attempt revokes completion, even after all forward actions ran.
  EXPECT_FALSE(lease->Complete(&error)); EXPECT_FALSE(lease->ApplyNext(&error, &path));
  service->refuse_stop = false;
  ASSERT_TRUE(lease->Rollback(&error, &path)); EXPECT_EQ(Read(), "original");
  NtpdDeploymentContext absent(nullptr, file);
  EXPECT_EQ(absent.Prepare(before, proposed, &error, &path), nullptr);
  NtpdDeploymentContext bad(std::make_unique<Service>(), file + std::string("\0bad", 4));
  EXPECT_EQ(bad.Prepare(before, proposed, &error, &path), nullptr);
}
}  // namespace
}  // namespace dang::ntp
