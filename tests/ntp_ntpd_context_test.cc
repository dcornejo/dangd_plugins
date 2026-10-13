// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Deployment lifetime and abandoned-checkpoint recovery regression. */
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <atomic>
#include <thread>
#include <unistd.h>
#include "plugins/ntp/src/freebsd/ntpd_context.h"
#include "plugins/common/resource_lease.h"
#include <fcntl.h>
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
  EXPECT_FALSE(lease->RetainRecovery(&error));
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
TEST_F(ContextTest, ExplicitRecoveryHandoffIsBookkeepingOnlyAndPinsFailedUndo) {
  auto lease = context->Prepare(before, proposed, &error, &path); ASSERT_NE(lease, nullptr);
  EXPECT_FALSE(lease->RetainRecovery(&error));  // Unused is not native uncertainty.
  for (const auto& action : lease->actions()) { (void)action; ASSERT_TRUE(lease->ApplyNext(&error, &path)); }
  service->refuse_stop = true;
  EXPECT_FALSE(lease->Rollback(&error, &path));
  const auto image = Read();
  const auto count = service->mutations;
  ASSERT_TRUE(lease->RetainRecovery(&error)) << error;
  EXPECT_TRUE(lease->RetainRecovery(&error));
  EXPECT_EQ(service->mutations, count); EXPECT_EQ(Read(), image);
  EXPECT_TRUE(context->recovery_pending());
  EXPECT_FALSE(lease->Complete(&error)); EXPECT_FALSE(lease->ApplyNext(&error, &path));
  EXPECT_EQ(context->Prepare(before, proposed, &error, &path), nullptr);
  EXPECT_FALSE(context->Shutdown(&error));
  EXPECT_FALSE(context->Recover(&error, &path)); EXPECT_TRUE(context->recovery_pending());
  service->refuse_stop = false;
  ASSERT_TRUE(context->Recover(&error, &path)) << error;
  EXPECT_EQ(Read(), "original"); EXPECT_TRUE(service->active);
  auto next = context->Prepare(before, proposed, &error, &path); ASSERT_NE(next, nullptr);
  const auto recovered_count = service->mutations;
  // Stale acknowledgement/release cannot clear or reverse the newer lease.
  EXPECT_TRUE(lease->RetainRecovery(&error)); EXPECT_TRUE(lease->Rollback(&error, &path));
  lease.reset(); EXPECT_EQ(service->mutations, recovered_count);
  EXPECT_FALSE(context->Recover(&error, &path));
  ASSERT_TRUE(next->Rollback(&error, &path));
  EXPECT_FALSE(next->RetainRecovery(&error));
}
TEST_F(ContextTest, ExplicitFailedCaptureHandoffSurvivesPreparedRelease) {
  auto lease = context->Prepare(before, proposed, &error, &path); ASSERT_NE(lease, nullptr);
  service->readable = false;
  EXPECT_FALSE(lease->ApplyNext(&error, &path));
  ASSERT_TRUE(lease->RetainRecovery(&error));
  lease.reset(); EXPECT_TRUE(context->recovery_pending());
  ASSERT_TRUE(context->Recover(&error, &path));
  EXPECT_FALSE(context->recovery_pending()); EXPECT_EQ(service->mutations, 0U);
  EXPECT_EQ(Read(), "original");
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
TEST_F(ContextTest, DependencyOwnerSurvivesCallerReleaseAndDiesAfterService) {
  struct Resources { bool* dead; ~Resources() { *dead = true; } };
  class AnchoredService final : public TimeService {
   public:
    AnchoredService(std::weak_ptr<Resources> resources, bool* ordered)
        : resources_(std::move(resources)), ordered_(ordered) {}
    ~AnchoredService() override { *ordered_ = !resources_.expired(); }
    bool Active(bool* value, std::string*) override { *value = false; return !resources_.expired(); }
    bool SetActive(bool, std::string*) override { return !resources_.expired(); }
   private:
    std::weak_ptr<Resources> resources_;
    bool* ordered_;
  };
  bool dead = false, ordered = false;
  auto resources = std::make_shared<Resources>(); resources->dead = &dead;
  auto deployment = std::make_unique<NtpdDeploymentContext>(
      std::make_unique<AnchoredService>(resources, &ordered), file, "", resources);
  resources.reset(); EXPECT_FALSE(dead);
  auto lease = deployment->Prepare(before, before, &error, &path); ASSERT_NE(lease, nullptr);
  ASSERT_TRUE(lease->Complete(&error));
  ASSERT_TRUE(deployment->Shutdown(&error));
  deployment.reset(); EXPECT_FALSE(dead); // Even a completed handle pins dependencies.
  EXPECT_TRUE(lease->Rollback(&error, &path));
  lease.reset(); EXPECT_TRUE(dead); EXPECT_TRUE(ordered);
}
TEST_F(ContextTest, ConcurrentPreparationsIssueExactlyOneLease) {
  // Retain the winning handle until both attempts have finished; otherwise a
  // valid sequential release/reacquire could be mistaken for overlapping leases.
  std::unique_ptr<NtpdPreparedLease> first, second;
  std::atomic<unsigned> arrived{0};
  auto prepare = [&](std::unique_ptr<NtpdPreparedLease>& output) {
    std::string diagnostic, where;
    arrived.fetch_add(1);
    while (arrived.load() != 2) std::this_thread::yield();
    output = context->Prepare(before, proposed, &diagnostic, &where);
  };
  std::thread a(prepare, std::ref(first)), b(prepare, std::ref(second));
  a.join(); b.join();
  EXPECT_NE(static_cast<bool>(first), static_cast<bool>(second));
  EXPECT_EQ(service->mutations, 0U);
  first.reset(); second.reset(); EXPECT_FALSE(context->recovery_pending());
}
TEST_F(ContextTest, CooperativeAuthoritySurvivesAbandonedNativeRecovery) {
  const auto authority_root = std::filesystem::canonical(root).string();
  const int fd = open((root + "/authority").c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
  ASSERT_GE(fd, 0); close(fd);
  auto authority = native::AcquireResourceLease(authority_root, "authority", getuid(), true, &error);
  ASSERT_NE(authority, nullptr) << error;
  auto deployment = std::make_shared<NtpdDeploymentContext>(
      std::make_unique<Service>(), file, "", authority);
  authority.reset();
  auto prepared = deployment->Prepare(before, proposed, &error, &path); ASSERT_NE(prepared, nullptr);
  for (const auto& action : prepared->actions()) {
    (void)action; ASSERT_TRUE(prepared->ApplyNext(&error, &path)) << error;
  }
  prepared.reset(); EXPECT_TRUE(deployment->recovery_pending());
  EXPECT_EQ(native::AcquireResourceLease(authority_root, "authority", getuid(), true, &error), nullptr);
  ASSERT_TRUE(deployment->Recover(&error, &path)); ASSERT_TRUE(deployment->Shutdown(&error));
  // Resolving recovery is not authority release: the deployment still owns it.
  EXPECT_EQ(native::AcquireResourceLease(authority_root, "authority", getuid(), true, &error), nullptr);
  deployment.reset();
  EXPECT_NE(native::AcquireResourceLease(authority_root, "authority", getuid(), true, &error), nullptr);
}
}  // namespace
}  // namespace dang::ntp
