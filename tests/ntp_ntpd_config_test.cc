// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Portable FreeBSD ntpd translation and semantic-refusal regression. */
#include <gtest/gtest.h>
#include "plugins/ntp/src/freebsd/ntpd_config.h"
#include "plugins/ntp/src/ntp_adapter.h"
namespace dang::ntp {
namespace {
Config Example() {
  Config config;
  config.present = true;
  UnicastAssociation server;
  server.address = "192.0.2.10";
  server.type = "uc-server";
  server.prefer = server.burst = server.iburst = true;
  server.common.minpoll = 4;
  server.common.maxpoll = 17;
  UnicastAssociation peer;
  peer.address = "2001:db8::10";
  peer.type = "uc-peer";
  peer.common.version = 3;
  config.unicast = {server, peer};
  return config;
}
TEST(NtpNtpdConfig, PreservesExactServerAndPeerOptions) {
  std::string image, error, path;
  ASSERT_TRUE(RenderNtpdConfig(Example(), &image, &error, &path)) << error;
  EXPECT_EQ(image, "# Managed by the dangd RFC 9249 plugin. Do not edit.\n"
                   "server 192.0.2.10 minpoll 4 maxpoll 17 version 4 prefer burst iburst\n"
                   "peer 2001:db8::10 minpoll 6 maxpoll 10 version 3\n");
}
TEST(NtpNtpdConfig, AbsenceAndFailureDiscardPriorOutput) {
  std::string image = "old", error, path;
  EXPECT_TRUE(RenderNtpdConfig({}, &image, &error, &path));
  EXPECT_TRUE(image.empty());
  auto config = Example();
  config.unicast.back().common.port = 1123;
  EXPECT_FALSE(RenderNtpdConfig(config, &image, &error, &path));
  EXPECT_TRUE(image.empty());
  EXPECT_EQ(path, "/ietf-ntp:ntp/unicast-configuration/port");
}
TEST(NtpNtpdConfig, RejectsAuthenticationWithoutLeakingKeys) {
  auto config = Example();
  config.authentication_keys.push_back({.id = 7, .algorithm = "hmac-sha-256",
                                        .hexadecimal = "private-secret"});
  std::string image, error, path;
  EXPECT_FALSE(RenderNtpdConfig(config, &image, &error, &path));
  EXPECT_TRUE(image.empty());
  EXPECT_EQ(error.find("private-secret"), std::string::npos);
}
TEST(NtpNtpdConfig, RejectsSpecialAddressesAndDirectiveInjection) {
  for (const char* address : {"127.127.1.0", "224.0.1.1", "ff05::101", "::",
                              "::ffff:127.127.1.0", "0.0.0.0", "192.0.2.1\nserver 1.2.3.4"}) {
    auto config = Example();
    config.unicast[0].address = address;
    std::string image, error, path;
    EXPECT_FALSE(RenderNtpdConfig(config, &image, &error, &path));
    EXPECT_TRUE(image.empty());
    EXPECT_EQ(path, "/ietf-ntp:ntp/unicast-configuration/address");
  }
  auto config = Example();
  config.unicast[0].address = "192.0.2.1";
  config.unicast[0].address.push_back('\0');
  config.unicast[0].address += "\nserver 1.2.3.4";
  std::string image, error, path;
  EXPECT_FALSE(RenderNtpdConfig(config, &image, &error, &path));
  EXPECT_TRUE(image.empty());
}
TEST(NtpNtpdConfig, RefusesEveryUnmappedIntentAndPollClamping) {
  for (unsigned variation = 0; variation < 11; ++variation) {
    auto config = Example();
    auto& peer = config.unicast.back();
    switch (variation) {
      case 0: config.port = 1123; break;
      case 1: config.refclock_master_stratum = 8; break;
      case 2: config.authentication_enabled = true; break;
      case 3: config.access_rules.push_back({"peer", "acl"}); break;
      case 4: peer.source_interface = "vtnet1"; break;
      case 5: peer.common.key_id = 7; break;
      case 6: peer.common.minpoll = 3; break;
      case 7: peer.common.maxpoll = 18; break;
      case 8: peer.common.minpoll = 11; break;
      case 9: peer.common.version = 2; break;
      case 10: peer.iburst = true; break;
    }
    std::string image, error, path;
    EXPECT_FALSE(RenderNtpdConfig(config, &image, &error, &path)) << variation;
    EXPECT_TRUE(image.empty());
    EXPECT_TRUE(path.starts_with("/ietf-ntp:ntp/"));
  }
}
TEST(NtpNtpdConfig, FreeBsdAdapterValidatesButDoesNotClaimNativeCompletion) {
  std::string error, path;
  auto adapter = CreateNativeAdapter("ntpd", &error, &path);
  ASSERT_TRUE(adapter) << error;
  EXPECT_EQ(adapter->descriptor().platform, Platform::kFreeBsd);
  EXPECT_FALSE(adapter->descriptor().configuration_ready);
  EXPECT_FALSE(adapter->descriptor().operational_ready);
  auto config = Example();
  EXPECT_TRUE(adapter->ValidateConfig(config, &error, &path));
  config.port = 1123;
  EXPECT_FALSE(adapter->ValidateConfig(config, &error, &path));
  EXPECT_EQ(path, "/ietf-ntp:ntp/port");
  AdapterCheckpoint checkpoint;
  PlannedAction action;
  action.id = "configure-listener-port";
  EXPECT_FALSE(adapter->ApplyAction({}, config, action, &checkpoint, &error,
                                    &path));
  EXPECT_FALSE(checkpoint.applied);
  std::string xml = "old";
  EXPECT_FALSE(adapter->OperationalXml(&xml, &error, &path));
  EXPECT_TRUE(xml.empty());
}
}  // namespace
}  // namespace dang::ntp
