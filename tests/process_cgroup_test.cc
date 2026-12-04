// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Portable grammar and Linux root-only empty cgroup identity tests.
 * Native cases create/remove only unique empty fixture cgroups, never migrate a
 * process or change controllers. Unprivileged/unavailable fixtures are skipped;
 * run this binary explicitly as root for complete Linux native evidence.
 */
#include "plugins/common/process_cgroup.h"
#include "plugins/common/cgroup_identity.h"
#include <gtest/gtest.h>
#if defined(__linux__)
#include <cerrno>
#include <cstdlib>
#include <sched.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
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
TEST(ProcessCgroup, InvalidIdentityPolicyRefusesWithoutNativeFallback) {
  std::string error;
  for (const auto* path : {"", "/", "relative", "/../system.slice"}) {
    EXPECT_EQ(PinLinuxUnifiedCgroup(path, &error), nullptr);
    EXPECT_EQ(error, "invalid expected unified cgroup policy");
  }
}
#if defined(__linux__)
struct EmptyCgroup {
  std::string root, leaf, relative;
  bool ready = false;
  EmptyCgroup() {
    // mkdtemp proves ownership without overwriting or reusing another cgroup.
    char pattern[] = "/sys/fs/cgroup/dang-cgroup-identity-XXXXXX";
    const char* created = mkdtemp(pattern);
    if (!created) return;
    root = created; leaf = root + "/leaf";
    relative = root.substr(std::string("/sys/fs/cgroup").size()) + "/leaf";
    ready = mkdir(leaf.c_str(), 0700) == 0;
  }
  ~EmptyCgroup() {
    if (root.empty()) return;
    // Cgroup virtual control files are removed by kernel rmdir semantics. No
    // recursive deletion, controller writes or unrelated path is permitted.
    const int removed = rmdir(leaf.c_str());
    EXPECT_TRUE(removed == 0 || errno == ENOENT);
    EXPECT_EQ(rmdir(root.c_str()), 0);
  }
};
TEST(ProcessCgroup, NativeIdentityRetainsDirectoryWithoutDeletingOnRelease) {
  if (geteuid() != 0) GTEST_SKIP() << "explicit root-only empty-cgroup fixture";
  EmptyCgroup group;
  if (!group.ready) GTEST_SKIP() << "requires writable cgroup-v2 root for empty fixture";
  std::string error = "stale";
  auto identity = PinLinuxUnifiedCgroup(group.relative, &error);
  ASSERT_NE(identity, nullptr) << error;
  EXPECT_TRUE(error.empty());
  EXPECT_TRUE(identity->Verify(&error)) << error;
  EXPECT_TRUE(identity->Verify(nullptr));
  identity.reset();
  struct stat state{};
  EXPECT_EQ(stat(group.leaf.c_str(), &state), 0); // Destruction does not remove it.
}
TEST(ProcessCgroup, RemovalAndSamePathRecreationNeverReplaceRetainedIdentity) {
  if (geteuid() != 0) GTEST_SKIP() << "explicit root-only empty-cgroup fixture";
  EmptyCgroup group;
  if (!group.ready) GTEST_SKIP() << "requires writable cgroup-v2 root for empty fixture";
  std::string error;
  auto original = PinLinuxUnifiedCgroup(group.relative, &error);
  ASSERT_NE(original, nullptr) << error;
  ASSERT_EQ(rmdir(group.leaf.c_str()), 0);
  EXPECT_FALSE(original->Verify(&error));
  EXPECT_EQ(error, "retained cgroup path changed or is unavailable");
  ASSERT_EQ(mkdir(group.leaf.c_str(), 0700), 0);
  EXPECT_FALSE(original->Verify(&error));
  auto replacement = PinLinuxUnifiedCgroup(group.relative, &error);
  ASSERT_NE(replacement, nullptr) << error;
  EXPECT_TRUE(replacement->Verify(&error));
  EXPECT_FALSE(original->Verify(&error)); // No implicit adoption of replacement.
}
TEST(ProcessCgroup, ReaderNamespaceChangeInChildRefusesWithoutChangingParentView) {
  if (geteuid() != 0) GTEST_SKIP() << "explicit root-only empty-cgroup fixture";
  EmptyCgroup group;
  if (!group.ready) GTEST_SKIP() << "requires writable cgroup-v2 root for empty fixture";
  std::string error;
  auto identity = PinLinuxUnifiedCgroup(group.relative, &error);
  ASSERT_NE(identity, nullptr) << error;
  const pid_t child = fork();
  ASSERT_GE(child, 0);
  if (child == 0) {
    if (unshare(CLONE_NEWCGROUP) != 0) _exit(77);
    const bool refused = !identity->Verify(&error) &&
        error == "reader cgroup namespace changed or cannot be inspected";
    _exit(refused ? 0 : 1);
  }
  int status = 0;
  pid_t observed;
  do { observed = waitpid(child, &status, 0); } while (observed < 0 && errno == EINTR);
  ASSERT_EQ(observed, child); ASSERT_TRUE(WIFEXITED(status));
  if (WEXITSTATUS(status) == 77) GTEST_SKIP() << "kernel policy denies private cgroup namespace";
  EXPECT_EQ(WEXITSTATUS(status), 0);
  EXPECT_TRUE(identity->Verify(&error)) << error;
}
#else
TEST(ProcessCgroup, NativeIdentityUnsupportedPlatformRefuses) {
  std::string error;
  EXPECT_EQ(PinLinuxUnifiedCgroup(expected, &error), nullptr);
  EXPECT_EQ(error, "native cgroup identity requires Linux");
}
#endif
}
}
