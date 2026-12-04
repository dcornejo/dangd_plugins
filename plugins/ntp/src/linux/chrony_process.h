// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_NTP_CHRONY_PROCESS_H_
#define DANG_PLUGINS_NTP_CHRONY_PROCESS_H_
#include <sys/types.h>

#include <cstdint>
#include <string>
#include <vector>
#include "plugins/common/process_credentials.h"
#include "plugins/common/process_identity.h"
#include <memory>
namespace dang::ntp {
/**
 * Pin a live Linux process with pidfd_open, compare its executable inode,
 * exact NUL-delimited argv, all four UIDs/GIDs and exact supplementary groups
 * through a retained proc directory, require user/active-PID namespaces matching
 * the trusted inspector thread, compare exact unified cgroup membership to the
 * caller's manager-reported expected_cgroup, and reject exit during observation. No
 * process is signalled or spawned. Credentials are one bounded status snapshot,
 * not retained authority against later re-exec or privilege/group/namespace
 * changes. Caller must establish that the inspector itself has the intended
 * host namespace context and a compatible manager/reader cgroup namespace view.
 * Cgroup v1/hybrid and delegated descendant membership are unsupported. Cgroup
 * directory identity is pinned and rechecked during this call, but references
 * are released on return. The captured network namespace object must also remain
 * identical across these observations; its intended initial provenance, mount
 * membership, continuous migration fencing and exclusive ownership are not
 * attested. A process's current namespace need not be a socket's creation namespace.
 */
bool ValidateChronyProcess(std::uint32_t pid, const std::string& executable,
                           const std::vector<std::string>& arguments,
                           const native::ProcessCredentialPolicy&,
                           const std::string& expected_cgroup, std::string* error);
/** Inspect once and retain pidfd, proc directory, trusted executable inode and
 * genuine cgroup-v2 root/leaf plus reader cgroup namespace and process network
 * namespace references. Network namespace identity is checked around process
 * verification and UDP inspection; an observed move refuses without recapture.
 * Later Verify calls recheck the same process and frozen policy, not a fresh PID
 * lookup. The executable pathname must still name the retained inode. Failures
 * never release/adopt/restart implicitly; destruction closes descriptors only.
 * Missing/recreated cgroup paths and reader namespace drift refuse. Initial
 * manager/view association remains trusted caller policy. Membership and
 * credential/user/PID-namespace contents are revalidated snapshots, not endpoint
 * authority or continuous protection against changes after inspection. Pinning
 * ns/net preserves object identity but establishes neither intended initial
 * namespace policy nor socket-creation namespace/reply attribution.
 */
std::unique_ptr<native::ProcessIdentity> PinChronyProcess(std::uint32_t pid,
    const std::string& executable, const std::vector<std::string>& arguments,
    const native::ProcessCredentialPolicy&, const std::string& expected_cgroup,
    std::string* error);
}  // namespace dang::ntp
#endif
