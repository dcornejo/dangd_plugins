// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Separate explicit host discipline from fail-safe isolated test policy. */
#include "plugins/ntp/src/freebsd/ntpd_owned.h"
namespace dang::ntp {
bool ValidateNtpdOwnedPolicy(const NtpdOwnedPolicy& policy, std::string* error) {
  if (error) error->clear();
  auto fail = [&](const char* text) { if (error) *error = text; return false; };
  if (!policy.confinement_owner || !policy.probe || policy.process_timeout.count() < 1 ||
      policy.process_timeout.count() > 30000 || policy.readiness_timeout.count() < 1 ||
      policy.readiness_timeout.count() > 30000)
    return fail("ntpd owner requires authority/probe lifetime and bounded timeouts");
  switch (policy.clock_policy) {
    case NtpdClockPolicy::kClockDeniedJail:
      if (policy.clock_jail <= 0 || policy.admit_host_clock)
        return fail("clock-denied mode requires a jail and cannot admit host clock authority");
      return true;
    case NtpdClockPolicy::kHostClockDiscipline:
      if (policy.clock_jail != 0 || policy.allow_temporary_ancestors ||
          !policy.native_prefix.empty() || !policy.admit_host_clock)
        return fail("host clock discipline requires explicit admission without jail or test policy");
      return true;
  }
  return fail("unknown ntpd clock policy");
}
}
