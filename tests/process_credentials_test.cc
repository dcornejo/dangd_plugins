// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Linux credential grammar tested portably; no process or clock I/O. */
#include "plugins/common/process_credentials.h"
#include <gtest/gtest.h>
namespace dang::native {
namespace {
std::string Snapshot(const std::string& uid = "7 7 7 7", const std::string& gid = "8 8 8 8",
    const std::string& groups = "8 9") {
  return "Name:\tignored\nUid:\t" + uid + "\nGid:\t" + gid + "\nGroups:\t" + groups + "\n";
}
const ProcessCredentialPolicy policy{7, 8, {8, 9}};
TEST(ProcessCredentials, ExactIdsAndGroupMembershipIgnoreOnlyGroupOrder) {
  std::string error = "stale";
  EXPECT_TRUE(ValidateLinuxProcCredentials(Snapshot(), policy, &error)); EXPECT_TRUE(error.empty());
  EXPECT_TRUE(ValidateLinuxProcCredentials(Snapshot("7\t7 7 7", "8 8\t8 8", "9 8"), policy, &error));
  EXPECT_TRUE(ValidateLinuxProcCredentials("Groups:9 8\nGid:8 8 8 8\nOther:ignore\nUid:7 7 7 7", policy, &error));
}
TEST(ProcessCredentials, EveryRealEffectiveSavedAndFilesystemSlotIsMandatory) {
  std::string error;
  for (unsigned slot = 0; slot < 4; ++slot) {
    std::string users, groups;
    for (unsigned i = 0; i < 4; ++i) {
      users += (i == slot ? "6 " : "7 "); groups += (i == slot ? "6 " : "8 ");
    }
    EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot(users), policy, &error));
    EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", groups), policy, &error));
  }
}
TEST(ProcessCredentials, MissingDuplicateOrWrongFieldCountsFailClosed) {
  std::string error;
  for (const auto* line : {"Uid:\t7 7 7 7\n", "Gid:\t8 8 8 8\n", "Groups:\t8 9\n"}) {
    auto missing = Snapshot(); const auto offset = missing.find(line);
    ASSERT_NE(offset, std::string::npos); missing.erase(offset, std::string(line).size());
    EXPECT_FALSE(ValidateLinuxProcCredentials(missing, policy, &error));
    EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot() + line, policy, &error));
  }
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7"), policy, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7 7"), policy, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", "8 8 8"), policy, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", "8 8 8 8 8"), policy, &error));
}
TEST(ProcessCredentials, SignedOverflowAndTrailingGarbageNeverBecomeIds) {
  std::string error;
  for (const auto* value : {"-1", "+7", "4294967296", "7junk", "7\r", "secret-token"}) {
    EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot(std::string(value) + " 7 7 7"), policy, &error));
    EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", std::string(value) + " 8 8 8"), policy, &error));
    EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", "8 8 8 8", std::string(value) + " 9"), policy, &error));
    EXPECT_EQ(error.find("secret-token"), std::string::npos);
  }
  EXPECT_TRUE(ValidateLinuxProcCredentials(Snapshot("4294967295 4294967295 4294967295 4294967295"),
      {UINT32_MAX, 8, {8, 9}}, &error));
}
TEST(ProcessCredentials, SupplementaryGroupsAreAnExactSetNotAnAllowlist) {
  std::string error;
  for (const auto* groups : {"", "8", "9", "8 8 9", "8 9 10"})
    EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", "8 8 8 8", groups), policy, &error));
  EXPECT_TRUE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", "8 8 8 8", ""), {7, 8, {}}, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot(), {7, 8, {9, 8}}, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot(), {7, 8, {8, 8, 9}}, &error));
}
TEST(ProcessCredentials, SnapshotAndGroupAllocationsStayBounded) {
  std::string error;
  EXPECT_FALSE(ValidateLinuxProcCredentials("", policy, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot() + std::string(65536, 'x'), policy, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot() + std::string(1, '\0'), policy, &error));
  auto large = policy; large.supplementary_groups.clear(); std::string groups;
  for (std::uint32_t i = 0; i < 4096; ++i) {
    large.supplementary_groups.push_back(i); groups += std::to_string(i) + " ";
  }
  EXPECT_TRUE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", "8 8 8 8", groups), large, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("7 7 7 7", "8 8 8 8", groups + "4096"), large, &error));
  large.supplementary_groups.push_back(4096);
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot(), large, &error));
}
TEST(ProcessCredentials, RootPrimaryGroupDoesNotImplySupplementaryMembership) {
  // Linux/systemd can launch UID/GID 0 with Groups empty. The primary GID is
  // already checked in all four Gid fields; it is not an implicit Groups entry.
  // An empty expected set is exact, never a request to skip group validation.
  std::string error;
  EXPECT_TRUE(ValidateLinuxProcCredentials(Snapshot("0 0 0 0", "0 0 0 0", " \t"),
      {0, 0, {}}, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("0 0 0 0", "0 0 0 0", "0"),
      {0, 0, {}}, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("0 0 0 0", "0 0 0 0", ""),
      {0, 0, {0}}, &error));
  EXPECT_FALSE(ValidateLinuxProcCredentials(Snapshot("0 0 0 0", "0 0 0 0", "1"),
      {0, 0, {}}, &error));
}
}
}
