// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Real scratch filesystem preflight, never time daemon execution. */
#include <gtest/gtest.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include "plugins/ntp/src/freebsd/ntpd_deployment.h"
#include "plugins/common/trusted_path.h"
namespace dang::ntp {
namespace {
class NtpdDeploymentTest : public testing::Test {
 protected:
  void SetUp() override {
    char pattern[] = "/tmp/dang-ntpd-deployment-XXXXXX";
    const char* created = mkdtemp(pattern);
    ASSERT_NE(created, nullptr);
    root = std::filesystem::canonical(created).string();
    binary = root + "/ntpd-image";
    std::ofstream(binary) << "not an executable-format claim";
    ASSERT_EQ(chmod(binary.c_str(), 0500), 0);
  }
  void TearDown() override { if (!root.empty()) std::filesystem::remove_all(root); }
  bool Prepare(NtpdDeployment* output) {
    return PrepareNtpdDeployment(binary, root, geteuid(), true, output, &error);
  }
  void Empty(const NtpdDeployment& output) {
    EXPECT_EQ(output.executable, -1); EXPECT_EQ(output.directory, -1);
    EXPECT_TRUE(output.arguments.empty()); EXPECT_TRUE(output.configuration.empty());
  }
  std::string root, binary, error;
};
TEST_F(NtpdDeploymentTest, PinsBinaryAndBuildsExactForegroundInvocation) {
  NtpdDeployment output;
  ASSERT_TRUE(Prepare(&output)) << error;
  EXPECT_EQ(output.arguments, std::vector<std::string>({binary, "-n", "-c",
      root + "/managed.conf", "-p", root + "/ntpd.pid", "-f", root + "/ntpd.drift"}));
  EXPECT_NE(fcntl(output.executable, F_GETFD) & FD_CLOEXEC, 0);
  EXPECT_NE(fcntl(output.directory, F_GETFD) & FD_CLOEXEC, 0);
  struct stat pinned{}, replaced{};
  ASSERT_EQ(fstat(output.executable, &pinned), 0);
  ASSERT_EQ(rename(binary.c_str(), (binary + ".old").c_str()), 0);
  std::ofstream(binary) << "replacement pathname";
  ASSERT_EQ(stat(binary.c_str(), &replaced), 0);
  EXPECT_NE(pinned.st_ino, replaced.st_ino);
  struct stat retained{}; ASSERT_EQ(fstat(output.executable, &retained), 0);
  EXPECT_EQ(retained.st_ino, pinned.st_ino);
}
TEST_F(NtpdDeploymentTest, RejectsSymlinkExecutableAndDirectory) {
  ASSERT_EQ(rename(binary.c_str(), (binary + ".real").c_str()), 0);
  ASSERT_EQ(symlink((binary + ".real").c_str(), binary.c_str()), 0);
  NtpdDeployment output;
  EXPECT_FALSE(Prepare(&output)); Empty(output);
  const auto link = root + "/alias";
  ASSERT_EQ(symlink(root.c_str(), link.c_str()), 0);
  EXPECT_FALSE(PrepareNtpdDeployment(binary + ".real", link, geteuid(), true, &output, &error));
  Empty(output);
}
TEST_F(NtpdDeploymentTest, RejectsWritableRootAndUnsafeExecutableModesOrLinks) {
  NtpdDeployment output;
  ASSERT_EQ(chmod(root.c_str(), 0770), 0);
  EXPECT_FALSE(Prepare(&output)); Empty(output);
  ASSERT_EQ(chmod(root.c_str(), 0700), 0);
  for (const mode_t mode : {mode_t{0520}, mode_t{04500}, mode_t{0400}}) {
    SCOPED_TRACE(mode);
    NtpdDeployment candidate;
    ASSERT_EQ(chmod(binary.c_str(), mode), 0);
    struct stat state{};
    ASSERT_EQ(stat(binary.c_str(), &state), 0);
    // Some sandbox filesystems discard set-ID bits. Only claim a set-ID test
    // when the requested on-disk mode actually exists.
    if ((mode & S_ISUID) && !(state.st_mode & S_ISUID)) continue;
    ASSERT_EQ(state.st_mode & 07777, mode);
    EXPECT_FALSE(Prepare(&candidate)); Empty(candidate);
  }
  ASSERT_EQ(chmod(binary.c_str(), 0500), 0);
  ASSERT_EQ(link(binary.c_str(), (binary + ".hardlink").c_str()), 0);
  EXPECT_FALSE(Prepare(&output)); Empty(output);
}
TEST_F(NtpdDeploymentTest, RejectsUnsafeConfigurationAndRuntimeFiles) {
  for (const auto* name : {"managed.conf", "ntpd.pid", "ntpd.drift"}) {
    const std::string file = root + "/" + name;
    NtpdDeployment output;
    ASSERT_EQ(symlink(binary.c_str(), file.c_str()), 0);
    EXPECT_FALSE(Prepare(&output)); Empty(output);
    ASSERT_EQ(unlink(file.c_str()), 0);
    std::ofstream(file) << "owned data";
    ASSERT_EQ(chmod(file.c_str(), 0660), 0);
    EXPECT_FALSE(Prepare(&output)); Empty(output);
    ASSERT_EQ(chmod(file.c_str(), 0600), 0);
    ASSERT_EQ(link(file.c_str(), (file + ".hardlink").c_str()), 0);
    EXPECT_FALSE(Prepare(&output)); Empty(output);
    ASSERT_EQ(unlink((file + ".hardlink").c_str()), 0);
    ASSERT_TRUE(Prepare(&output)) << error;
    ASSERT_EQ(unlink(file.c_str()), 0);
  }
}
TEST_F(NtpdDeploymentTest, RejectsSpecialFilesWithoutBlocking) {
  ASSERT_EQ(mkfifo((root + "/managed.conf").c_str(), 0600), 0);
  NtpdDeployment output;
  EXPECT_FALSE(Prepare(&output)); Empty(output);
}
TEST_F(NtpdDeploymentTest, RejectsNonNormalizedNulAndBroadPaths) {
  NtpdDeployment output;
  for (const auto& path : {std::string("relative"), root + "/../x", std::string("/"),
                          root + std::string("\0hidden", 7)}) {
    EXPECT_FALSE(PrepareNtpdDeployment(binary, path, geteuid(), true, &output, &error));
    Empty(output);
  }
  EXPECT_FALSE(PrepareNtpdDeployment(binary, root, geteuid(), false, &output, &error));
  Empty(output);  // Sticky temporary ancestors require explicit test policy.
  EXPECT_LT(native::OpenTrustedDirectory(root + "/../", geteuid(), true, &error), 0);
  EXPECT_LT(native::OpenTrustedDirectory("/tmp/", 0, true, &error), 0);
}
TEST_F(NtpdDeploymentTest, RefusesReuseAndPreservesExistingAuthority) {
  NtpdDeployment output;
  ASSERT_TRUE(Prepare(&output)); const int pinned = output.executable;
  EXPECT_FALSE(Prepare(&output)); EXPECT_EQ(output.executable, pinned);
  EXPECT_FALSE(Prepare(nullptr));
}
}  // namespace
}  // namespace dang::ntp
