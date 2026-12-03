// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Portable cgroup record grammar tests; no native I/O or migration. */
#include "plugins/common/process_cgroup.h"
#include <gtest/gtest.h>
namespace dang::native {
namespace {
constexpr auto expected = "/system.slice/owned.service";
TEST(ProcessCgroup, ExactUnifiedMembershipAcceptsOnlyOneOptionalTerminalLf) {
  std::string error = "stale";
  EXPECT_TRUE(ValidateLinuxUnifiedCgroup("0::/system.slice/owned.service\n", expected, &error));
  EXPECT_TRUE(error.empty());
  EXPECT_TRUE(ValidateLinuxUnifiedCgroup("0::/system.slice/owned.service", expected, nullptr));
  EXPECT_FALSE(ValidateLinuxUnifiedCgroup("0::/system.slice/owned.service\n\n", expected, &error));
}
TEST(ProcessCgroup, PrefixAncestorsDescendantsAndOtherUnitsNeverMatch) {
  std::string error;
  for (const auto* path : {"/system.slice", "/system.slice/owned.service/child",
                         "/system.slice/owned.service-other", "/system.slice/other.service"})
    EXPECT_FALSE(ValidateLinuxUnifiedCgroup(std::string("0::") + path, expected, &error));
}
TEST(ProcessCgroup, V1HybridDuplicateAndMalformedRecordsFailClosed) {
  std::string error;
  for (const auto* record : {"", "0::", "1:name=systemd:/system.slice/owned.service\n",
       "0:cpu:/system.slice/owned.service", "00::/system.slice/owned.service",
       " 0::/system.slice/owned.service", "0::/system.slice/owned.service\r\n",
       "0::/system.slice/owned.service\n0::/system.slice/owned.service\n",
       "0::/system.slice/owned.service\n1:cpu:/system.slice/owned.service\n"})
    EXPECT_FALSE(ValidateLinuxUnifiedCgroup(record, expected, &error));
}
TEST(ProcessCgroup, RootTraversalAndAmbiguousPathPoliciesRefuse) {
  std::string error;
  for (const auto* path : {"", "/", "relative", "/system.slice/", "/system.slice//owned.service",
       "/./owned.service", "/system.slice/../owned.service", "/bad name", "/bad\tname", "/bad\\name"}) {
    EXPECT_FALSE(ValidUnifiedCgroupPath(path));
    EXPECT_FALSE(ValidateLinuxUnifiedCgroup("0::/system.slice/owned.service", path, &error));
    EXPECT_FALSE(ValidateLinuxUnifiedCgroup(std::string("0::") + path, expected, &error));
  }
}
TEST(ProcessCgroup, SupportedPunctuationIsLiteralNotAnEscapeOrGlob) {
  const std::string path = "/custom.slice/worker@a:b_1-2.service";
  EXPECT_TRUE(ValidUnifiedCgroupPath(path));
  EXPECT_TRUE(ValidateLinuxUnifiedCgroup("0::" + path, path, nullptr));
  EXPECT_FALSE(ValidUnifiedCgroupPath("/worker*.service"));
}
TEST(ProcessCgroup, BoundsNulAndDiagnosticsDoNotDisclosePaths) {
  std::string error;
  const std::string limit = "/" + std::string(4095, 'x');
  EXPECT_TRUE(ValidateLinuxUnifiedCgroup("0::" + limit + "\n", limit, &error));
  EXPECT_FALSE(ValidUnifiedCgroupPath(limit + "x"));
  EXPECT_FALSE(ValidateLinuxUnifiedCgroup("0::" + limit + "x\n", limit, &error));
  EXPECT_FALSE(ValidateLinuxUnifiedCgroup(std::string("0::/secret") + '\0', expected, &error));
  EXPECT_FALSE(ValidateLinuxUnifiedCgroup("0::/private-secret", expected, &error));
  EXPECT_EQ(error.find("private-secret"), std::string::npos);
  EXPECT_EQ(error.find(expected), std::string::npos);
}
}
}
