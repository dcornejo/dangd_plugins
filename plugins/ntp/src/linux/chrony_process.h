// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_NTP_CHRONY_PROCESS_H_
#define DANG_PLUGINS_NTP_CHRONY_PROCESS_H_
#include <sys/types.h>

#include <cstdint>
#include <string>
#include <vector>
#include "plugins/common/process_credentials.h"
namespace dang::ntp {
/**
 * Pin a live Linux process with pidfd_open, compare its executable inode,
 * exact NUL-delimited argv, all four UIDs/GIDs and exact supplementary groups
 * through a retained proc directory, require user/active-PID namespaces matching
 * the trusted inspector thread, and reject exit during observation. No
 * process is signalled or spawned. Credentials are one bounded status snapshot,
 * not retained authority against later re-exec or privilege/group/namespace
 * changes. Caller must establish that the inspector itself has the intended
 * host namespace context; network/mount/cgroup membership is not attested.
 */
bool ValidateChronyProcess(std::uint32_t pid, const std::string& executable,
                           const std::vector<std::string>& arguments,
                           const native::ProcessCredentialPolicy&, std::string* error);
}  // namespace dang::ntp
#endif
