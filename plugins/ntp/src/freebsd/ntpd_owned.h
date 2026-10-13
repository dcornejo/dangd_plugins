// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Native owner construction, without daemon activation/adoption. */
#pragma once
#include "plugins/ntp/src/freebsd/ntpd_context.h"
#include "plugins/ntp/src/ready_time_service.h"
namespace dang::ntp {
/** Trusted plugin-local policy, never model XML or arbitrary command arguments.
 * Caller owns an exclusive endpoint inside a persistent clock-denied jail and
 * supplies a probe in that same endpoint namespace. confinement_owner pins all
 * borrowed jail/probe resources and must not create a cycle with this owner.
 * No LAN/host endpoint inference or daemon adoption is performed. The prefix
 * is trusted native policy; the temporary-ancestor exception is for explicit
 * disposable tests only. Normal installation should use a dedicated trusted
 * directory without that exception. Caller serializes access and retains the
 * returned context until compensation and observed Shutdown complete.
 */
struct NtpdOwnedPolicy {
  std::string directory;
  int clock_jail = 0;
  std::shared_ptr<void> confinement_owner;
  ReadyTimeService::Probe probe;
  std::string native_prefix;
  bool allow_temporary_ancestors = false;
  std::chrono::milliseconds process_timeout{3000};
  std::chrono::milliseconds readiness_timeout{8000};
};
/** Pin root-owned /usr/sbin/ntpd, directory, child record and lifecycle bundle.
 * Read-only preflight rejects missing lifetime/probe, invalid timeout, unsupported
 * platform or granted clock privilege. Construction does not create directories,
 * write configuration, fork, probe or start a daemon. Native launch rechecks jail
 * policy. Stable internal child storage and pinned executable outlive the ready
 * service, including after prepared release. Only explicit actions may mutate.
 * This does not certify probe/endpoint exclusivity, configuration syntax or a
 * filesystem sandbox, and cannot prevent external root from changing policy.
 * Destruction is not shutdown: dropping unresolved authority violates the caller
 * contract. Production bootstrap, safe unload and durable recovery remain separate.
 */
std::shared_ptr<NtpdDeploymentContext> CreateOwnedNtpdContext(
    NtpdOwnedPolicy policy, std::string* error);
}
