// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Read-only Linux user/PID namespace identity checks. */
#pragma once
#include <string>
namespace dang::native {
/** Compare user and active PID namespace handles from two genuine procfs
 * process directories. Both descriptors are borrowed and must remain open.
 * Reference provenance is the caller's policy responsibility: equality with
 * an arbitrary container does not prove membership in the initial host namespace.
 * Open namespace handles pin their identities until comparison completes; no
 * setns, unshare, account lookup, process creation or signaling occurs here.
 * Failure is closed on unsupported platforms, wrong descriptor types, unavailable
 * metadata or either mismatch, with no paths/IDs echoed in diagnostics.
 * This is a snapshot, not process liveness, stable credentials, cgroup/mount/net
 * authority, endpoint exclusivity or protection against later namespace changes.
 */
[[nodiscard]] bool ValidateLinuxProcessNamespaces(int process_directory,
    int reference_directory, std::string* error);
}
