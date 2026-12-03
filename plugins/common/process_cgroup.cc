// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Pure cgroup-v2 record validation shared by native inspectors. */
#include "plugins/common/process_cgroup.h"
namespace dang::native {
bool ValidateLinuxUnifiedCgroup(std::string_view snapshot, std::string_view expected,
    std::string* error) {
  if (error) error->clear();
  auto fail = [&](const char* text) { if (error) *error = text; return false; };
  if (!ValidUnifiedCgroupPath(expected)) return fail("invalid expected unified cgroup policy");
  if (snapshot.size() > 4100 || !snapshot.starts_with("0::"))
    return fail("invalid unified cgroup snapshot");
  if (snapshot.ends_with('\n')) snapshot.remove_suffix(1);
  const auto actual = snapshot.substr(3);
  if (!ValidUnifiedCgroupPath(actual)) return fail("invalid unified cgroup snapshot");
  return actual == expected || fail("process does not belong to the expected service cgroup");
}
}
