// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Binding matching and fail-closed metadata tests, no network mutations. */
#include <gtest/gtest.h>
#include "plugins/common/udp_owner.h"
namespace dang::native {
TEST(UdpOwner, ExactAndWildcardBindingsStayInTheirAddressFamily) {
  EXPECT_TRUE(HasLoopbackUdpBinding({{"127.0.0.1", 123}}, "127.0.0.1", 123));
  EXPECT_TRUE(HasLoopbackUdpBinding({{"0.0.0.0", 123}}, "127.0.0.1", 123));
  EXPECT_TRUE(HasLoopbackUdpBinding({{"::", 123}}, "::1", 123));
  EXPECT_FALSE(HasLoopbackUdpBinding({{"::", 123}}, "127.0.0.1", 123));
  EXPECT_FALSE(HasLoopbackUdpBinding({{"0.0.0.0", 123}}, "::1", 123));
}
TEST(UdpOwner, WrongPortRemoteOrMalformedExpectationsNeverMatch) {
  const std::vector<UdpBinding> bindings{{"127.0.0.1", 123}, {"192.0.2.1", 123}};
  EXPECT_FALSE(HasLoopbackUdpBinding(bindings, "127.0.0.1", 124));
  EXPECT_FALSE(HasLoopbackUdpBinding(bindings, "192.0.2.1", 123));
  EXPECT_FALSE(HasLoopbackUdpBinding(bindings, "localhost", 123));
  EXPECT_FALSE(HasLoopbackUdpBinding({{"127.0.0.1", 0}}, "127.0.0.1", 0));
}
TEST(UdpOwner, InvalidAuthorityClearsStaleOutputAndRefusesMissingOutput) {
  std::string error; std::vector<UdpBinding> bindings{{"127.0.0.1", 123}};
  EXPECT_FALSE(ReadOwnedUdpBindings({}, &bindings, &error)); EXPECT_TRUE(bindings.empty());
  EXPECT_FALSE(ReadOwnedUdpBindings({}, nullptr, &error));
  bindings = {{"127.0.0.1", 123}};
  EXPECT_FALSE(ReadOwnedUdpBindings({0, 1}, &bindings, &error)); EXPECT_TRUE(bindings.empty());
}
}
