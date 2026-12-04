// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Read-only Linux user/PID comparisons and retained network identity. */
#pragma once
#include <memory>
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
/** Retain one genuine network namespace object from a trusted procfs process
 * directory. Verify compares a borrowed process directory to that fixed object;
 * it never refreshes the baseline. Calls/destruction are serialized. Destruction
 * closes only the namespace descriptor, never enters or changes a namespace.
 * The handle can prolong namespace/resource lifetime until explicitly released.
 * Caller separately establishes process identity/liveness and initial namespace
 * policy. This detects observed drift, not changes between snapshots, endpoint
 * ownership or the namespace in which an existing socket was originally created.
 */
class ProcessNetworkNamespaceIdentity {
 public:
  virtual ~ProcessNetworkNamespaceIdentity() = default;
  virtual bool Verify(int process_directory, std::string* error) = 0;
};
/** Pin ns/net through genuine procfs and validate NS_GET_NSTYPE. Unsupported
 * platforms and unreadable/wrong-kind inputs refuse with no path/ID disclosure.
 * The input descriptor is borrowed; the returned owner retains its own handle.
 */
[[nodiscard]] std::unique_ptr<ProcessNetworkNamespaceIdentity>
PinLinuxProcessNetworkNamespace(int process_directory, std::string* error);
}
