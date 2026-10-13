// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Portable inhibition policy tests; no bus or operating-system changes. */
#include <gtest/gtest.h>
#include "plugins/common/systemd_unit.h"
namespace dang::native {
TEST(SystemdFencePolicy, PersistentMaskRequiresStableNonrunningState) {
  EXPECT_TRUE(PersistentSystemdFenceState("masked", "inactive", "masked"));
  EXPECT_TRUE(PersistentSystemdFenceState("masked", "failed", "masked"));
  for (const char* state : {"active", "activating", "deactivating", "reloading", "maintenance", ""})
    EXPECT_FALSE(PersistentSystemdFenceState("masked", state, "masked"));
  for (const char* state : {"loaded", "not-found", "error", "stub", ""})
    EXPECT_FALSE(PersistentSystemdFenceState("masked", "inactive", state));
}
TEST(SystemdFencePolicy, RuntimeDisabledMissingAndUnknownStatesAreNotPersistentFences) {
  for (const char* state : {"masked-runtime", "disabled", "enabled", "static", "alias",
                           "not-found", "generated", "transient", ""})
    EXPECT_FALSE(PersistentSystemdFenceState(state, "inactive", "masked"));
}
TEST(SystemdFencePolicy, OnlyExactConservativeServiceNamesQualify) {
  EXPECT_TRUE(ValidSystemdFenceUnit("chrony.service"));
  EXPECT_TRUE(ValidSystemdFenceUnit("ntpd@lab-1.service"));
  for (const char* name : {"", ".service", "/etc/chrony.service", "*.service", "ntpd.socket",
                         "ntpd.service\n", "ntpd service", "ntpd\\x2dtest.service"})
    EXPECT_FALSE(ValidSystemdFenceUnit(name));
  EXPECT_FALSE(ValidSystemdFenceUnit(std::string("ntpd\0other.service", 18)));
  EXPECT_FALSE(ValidSystemdFenceUnit(std::string(256, 'a') + ".service"));
}
}
