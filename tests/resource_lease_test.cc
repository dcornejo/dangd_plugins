// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Native cooperative lease tests in exact disposable directories. */
#include <gtest/gtest.h>
#include <filesystem>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "plugins/common/resource_lease.h"
namespace dang::native {
namespace {
class LeaseTest : public testing::Test {
 protected:
  void SetUp() override {
    char pattern[] = "/tmp/dang-resource-lease-XXXXXX";
    const char* created = mkdtemp(pattern); ASSERT_NE(created, nullptr);
    root = std::filesystem::canonical(created).string(); // macOS /tmp is a symlink.
    const int file = open((root + "/authority").c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
    ASSERT_GE(file, 0); close(file);
  }
  void TearDown() override { std::filesystem::remove_all(root); }
  auto Acquire() { return AcquireResourceLease(root, "authority", getuid(), true, &error); }
  std::string root, error;
};
TEST_F(LeaseTest, NonblockingExclusionSurvivesTemporaryOwnerRelease) {
  auto lease = Acquire(); ASSERT_NE(lease, nullptr) << error; EXPECT_TRUE(lease->Verify(&error));
  auto recovery_owner = lease; lease.reset();
  EXPECT_EQ(Acquire(), nullptr); EXPECT_TRUE(recovery_owner->Verify(&error));
  recovery_owner.reset(); EXPECT_NE(Acquire(), nullptr);
}
TEST_F(LeaseTest, ReplacementIsDetectedWithoutReacquisitionOrRepair) {
  auto lease = Acquire(); ASSERT_NE(lease, nullptr) << error;
  ASSERT_EQ(rename((root + "/authority").c_str(), (root + "/previous").c_str()), 0);
  const int file = open((root + "/authority").c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
  ASSERT_GE(file, 0); close(file);
  EXPECT_FALSE(lease->Verify(&error));
  // Advisory locks cannot fence privileged replacement: the new inode is a
  // different lease. The old owner refuses validation rather than claiming it.
  auto replacement = Acquire(); ASSERT_NE(replacement, nullptr);
  EXPECT_TRUE(replacement->Verify(&error)); EXPECT_FALSE(lease->Verify(&error));
}
TEST_F(LeaseTest, UnsafeFileAndNamesRefuseWithoutCreation) {
  EXPECT_EQ(AcquireResourceLease(root, "missing", getuid(), true, &error), nullptr);
  EXPECT_FALSE(std::filesystem::exists(root + "/missing"));
  for (const auto* name : {"../authority", ".", "..", "/authority"})
    EXPECT_EQ(AcquireResourceLease(root, name, getuid(), true, &error), nullptr);
  ASSERT_EQ(chmod((root + "/authority").c_str(), 0644), 0); EXPECT_EQ(Acquire(), nullptr);
  ASSERT_EQ(chmod((root + "/authority").c_str(), 0600), 0);
  ASSERT_EQ(link((root + "/authority").c_str(), (root + "/alias").c_str()), 0);
  EXPECT_EQ(Acquire(), nullptr);
}
TEST_F(LeaseTest, PermissionChangeFailsRevalidationWhileLockRemainsHeld) {
  auto lease = Acquire(); ASSERT_NE(lease, nullptr) << error;
  ASSERT_EQ(chmod((root + "/authority").c_str(), 0644), 0);
  EXPECT_FALSE(lease->Verify(&error)); EXPECT_EQ(Acquire(), nullptr);
  ASSERT_EQ(chmod((root + "/authority").c_str(), 0600), 0);
  EXPECT_TRUE(lease->Verify(&error)); EXPECT_EQ(Acquire(), nullptr);
}
}
}
