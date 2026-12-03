// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Portable, bounded checks of Linux proc-status credential records. */
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace dang::native {
/** Trusted expected IDs, not names resolved through mutable account databases.
 * Supplementary groups are a sorted unique set, including any primary group
 * actually installed as supplementary. Empty is an explicit empty set, not a
 * wildcard. The supported snapshot profile bounds this set to 4096 entries.
 */
struct ProcessCredentialPolicy {
  std::uint32_t uid = 0, gid = 0;
  std::vector<std::uint32_t> supplementary_groups;
};
/** Pure validation of one <=64KiB Linux /proc/PID/status snapshot. Require
 * exactly one Uid, Gid and Groups record, exact real/effective/saved/filesystem
 * IDs and supplementary membership. Reject signed/overflow/trailing fields,
 * duplicates and malformed/missing records. Group order is not authority;
 * observed groups are normalized before exact comparison. Unknown status keys
 * are ignored. Diagnostics never echo status data or supplied credential values.
 * This does not acquire a process handle or establish snapshot provenance,
 * namespace/capability/cgroup identity, or protection against later changes.
 */
bool ValidateLinuxProcCredentials(std::string_view status,
    const ProcessCredentialPolicy&, std::string* error);
}
