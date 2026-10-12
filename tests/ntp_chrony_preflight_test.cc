// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Checks the exclusive wrapper boundary and secret-free failures. */
#include <gtest/gtest.h>
#include <vector>

#include "plugins/ntp/src/chrony_preflight.h"
namespace dang::ntp {
TEST(ChronyPreflight, RequiresExactlyOneLiteralInclude) {
  std::string error;
  EXPECT_TRUE(ValidateChronyWrapper(
      "# wrapper\npidfile /run/ntp.pid\ninclude /managed.conf\n",
      "/managed.conf", false, &error));
  EXPECT_FALSE(ValidateChronyWrapper("pidfile /run/ntp.pid\n", "/managed.conf",
                                     false, &error));
  EXPECT_FALSE(
      ValidateChronyWrapper("include /managed.conf\ninclude /managed.conf\n",
                            "/managed.conf", false, &error));
  EXPECT_FALSE(ValidateChronyWrapper("include /etc/*.conf\n", "/managed.conf",
                                     false, &error));
}
TEST(ChronyPreflight, RefusesUnmanagedPolicySourcesAndSecretArguments) {
  std::string error;
  for (const char* directive :
       {"server 192.0.2.1", "pool time.example", "sourcedir /run/dhcp",
        "confdir /etc/chrony/conf.d", "keyfile /secret-key-file", "port 123",
        "local stratum 8", "allow all"}) {
    EXPECT_FALSE(ValidateChronyWrapper(
        std::string("include /managed.conf\n") + directive, "/managed.conf",
        false, &error));
    EXPECT_EQ(error.find("secret-key-file"), std::string::npos);
  }
}
TEST(ChronyPreflight, AllowsOnlyExplicitLoopbackTestNetworking) {
  std::string error;
  const char* text =
      "bindaddress 127.0.0.1\nallow 127.0.0.1\ncmdport 0\ninclude "
      "/managed.conf\n";
  EXPECT_TRUE(ValidateChronyWrapper(text, "/managed.conf", true, &error));
  EXPECT_FALSE(ValidateChronyWrapper(text, "/managed.conf", false, &error));
  EXPECT_FALSE(
      ValidateChronyWrapper("bindaddress 0.0.0.0\ninclude /managed.conf\n",
                            "/managed.conf", true, &error));
}
TEST(ChronyPreflight, KeepsDisposableRuntimePathsOutOfHostConfiguration) {
  std::string error;
  const std::string fragment = "/tmp/dang-ntp-live-test/managed.conf";
  const std::string include = "include " + fragment + "\n";
  for (const auto& [directive, filename] :
       {std::pair{"pidfile", "chronyd.pid"},
        std::pair{"driftfile", "chronyd.drift"},
        std::pair{"logdir", "logs"},
        std::pair{"bindcmdaddress", "chronyd.sock"}}) {
    const std::string valid = std::string(directive) +
                             " /tmp/dang-ntp-live-test/" + filename + "\n";
    EXPECT_TRUE(ValidateChronyWrapper(include + valid, fragment, true, &error));
    EXPECT_FALSE(ValidateChronyWrapper(include + valid + valid, fragment, true,
                                       &error));
    for (const std::string& path :
         std::vector<std::string>{"/run/chrony/production-secret", fragment,
          "/tmp/dang-ntp-live-test/../chronyd.pid",
          "/tmp/dang-ntp-live-test-other/chronyd.pid"}) {
      EXPECT_FALSE(ValidateChronyWrapper(
          include + directive + " " + path, fragment, true, &error));
      EXPECT_EQ(error.find("production-secret"), std::string::npos);
    }
  }
}
TEST(ChronyPreflight, RejectsRepeatedInfrastructureInOrdinaryWrapper) {
  std::string error;
  EXPECT_FALSE(ValidateChronyWrapper(
      "include /managed.conf\npidfile /run/a.pid\npidfile /run/b.pid\n",
      "/managed.conf", false, &error));
}
}  // namespace dang::ntp
