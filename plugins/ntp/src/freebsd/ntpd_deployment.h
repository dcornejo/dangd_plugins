// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Nonsymbolic deployment preflight; never launches a time daemon. */
#pragma once
#include <sys/types.h>
#include <string>
#include <vector>
namespace dang::ntp {
/** Retained executable/directory authority, never a running process.
 * Destruction closes only these file descriptors. No copy/move is permitted.
 */
struct NtpdDeployment {
  NtpdDeployment() = default;
  ~NtpdDeployment();
  NtpdDeployment(const NtpdDeployment&) = delete;
  NtpdDeployment& operator=(const NtpdDeployment&) = delete;
  int executable = -1;
  int directory = -1;
  std::vector<std::string> arguments;
  std::string configuration;
};
/** Validate a dedicated directory and retain the checked binary, not reopen it
 * by name during launch. Production callers explicitly select /usr/sbin/ntpd
 * and owner=0; alternate binaries/owners are only explicit development inputs.
 * managed.conf may be absent before installation; existing managed.conf,
 * ntpd.pid and ntpd.drift must be single-link owned regular files with no
 * special mode bits or group/other writes. Root directory cannot be /.
 * Output must be empty and remains empty on failure. Fixed argv uses -n, -c,
 * -p and -f only, keeping configuration/PID/drift paths within the deployment.
 * Config contents must separately pass RenderNtpdConfig before installation.
 * No caller-supplied argv or wrapper commands are accepted here; this preflight
 * does not parse configuration directives (including includes).
 * This is not clock confinement, endpoint ownership, config locking, a jail,
 * syntax acceptance or a production enablement gate. Revalidate near mutation;
 * trusted owners can still replace pathname-based daemon files afterwards.
 */
bool PrepareNtpdDeployment(const std::string& binary, const std::string& root,
    uid_t owner, bool allow_temporary_ancestors, NtpdDeployment* deployment,
    std::string* error);
}  // namespace dang::ntp
