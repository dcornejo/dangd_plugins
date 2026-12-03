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
 * path equality is not a pinned identity or migration/recreation fence;
 * network/mount membership and exclusive ownership are not attested.
 */
bool ValidateChronyProcess(std::uint32_t pid, const std::string& executable,
                           const std::vector<std::string>& arguments,
                           const native::ProcessCredentialPolicy&,
                           const std::string& expected_cgroup, std::string* error);
/** Inspect once and retain pidfd, proc directory and trusted executable inode.
 * Later Verify calls recheck the same process and frozen policy, not a fresh PID
 * lookup. The executable pathname must still name the retained inode. Failures
 * never release/adopt/restart implicitly; destruction closes descriptors only.
 * Namespace/cgroup/credential contents remain revalidated snapshots, not pinned
 * endpoint/cgroup identity or protection against changes after inspection.
 */
std::unique_ptr<native::ProcessIdentity> PinChronyProcess(std::uint32_t pid,
    const std::string& executable, const std::vector<std::string>& arguments,
    const native::ProcessCredentialPolicy&, const std::string& expected_cgroup,
    std::string* error);
}  // namespace dang::ntp
#endif
