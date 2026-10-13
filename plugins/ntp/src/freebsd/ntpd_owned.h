// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Native owner construction, without daemon activation/adoption. */
#pragma once
#include <functional>
#include "plugins/ntp/src/freebsd/ntpd_context.h"
#include "plugins/ntp/src/ready_time_service.h"
namespace dang::ntp {
/** Clock-denied tests are not the production host clock-discipline policy. */
enum class NtpdClockPolicy { kClockDeniedJail, kHostClockDiscipline };
/** Trusted plugin-local policy, never model XML or arbitrary command arguments.
 * Caller owns an exclusive endpoint and supplies a probe in that namespace.
 * Clock-denied mode requires a persistent jail; host discipline requires explicit
 * read-only admission of exclusive host service/clock authority. The admission
 * callback must not stop/adopt daemons or change clocks; operator migration is
 * separate. confinement_owner anchors borrowed admission/endpoint/probe storage
 * (and jail storage in denied mode) without creating a cycle with this owner.
 * No LAN/host endpoint inference or daemon adoption is performed. The prefix
 * is trusted native policy; the temporary-ancestor exception is for explicit
 * disposable tests only. Normal installation should use a dedicated trusted
 * directory without that exception. Caller serializes access and retains the
 * returned context until compensation and observed Shutdown complete.
 */
struct NtpdOwnedPolicy {
  std::string directory;
  NtpdClockPolicy clock_policy = NtpdClockPolicy::kClockDeniedJail;
  int clock_jail = 0;
  std::shared_ptr<void> confinement_owner;
  ReadyTimeService::Probe probe;
  /** Required only for host discipline; retained and called by construction and
   * before/after every activation/readiness, never by pure validation or stop.
   * Must establish exclusive service/clock/endpoint authority, including other
   * OS time agents, beyond dangd's generic ntp resource-domain claim. No hidden
   * blanket permission or automatic takeover is supplied by this constructor.
   * A native known-agent snapshot veto follows successful admission; it does
   * not replace persistent service-restart exclusion or endpoint ownership.
   * Host construction additionally retains the pre-provisioned root-private
   * /var/run/dangd/host-clock.lock cooperative lease. Admission must establish
   * that all cooperating actors use this same local authority path.
   * Repeated calls must verify current OS restart/endpoint exclusion policy,
   * not blindly reuse the initial admission. They must tolerate the owned daemon
   * already being active and must not treat it as an unowned competitor.
   * This callback is a trusted provider policy, not an implemented OS fence.
   * A native known-agent scan also brackets activation/readiness, excluding
   * only the exact live procdesc child; it does not whitelist all ntpd processes.
   */
  std::function<bool(std::string*)> admit_host_clock;
  std::string native_prefix;
  bool allow_temporary_ancestors = false;
  std::chrono::milliseconds process_timeout{3000};
  std::chrono::milliseconds readiness_timeout{8000};
};
/** Pure policy checks; never invokes callbacks, queries OS state or mutates. */
bool ValidateNtpdOwnedPolicy(const NtpdOwnedPolicy& policy, std::string* error);
/** Pin root-owned /usr/sbin/ntpd, directory, child record and lifecycle bundle.
 * Read-only preflight rejects missing lifetime/probe, invalid timeout, unsupported
 * platform or unsafe clock policy. Host mode requires unjailed root, no jail/test prefix/
 * temporary-ancestor exception and successful explicit admission. Denied mode
 * rejects host admission and any clock grant. Construction does not create directories,
 * write configuration, fork, probe or start a daemon. Native launch rechecks jail
 * policy. Stable internal child storage and pinned executable outlive the ready
 * service, including after prepared release. Only explicit actions may mutate.
 * This does not certify probe/endpoint exclusivity, configuration syntax or a
 * filesystem sandbox, and cannot prevent external root from changing policy.
 * Destruction is not shutdown: dropping unresolved authority violates the caller
 * contract. Production bootstrap, safe unload and durable recovery remain separate.
 * Host rollback restores configuration/service state, never clock history or
 * previously applied clock corrections. No direct time-setting API is added.
 * Production listener/control ACL policy is separate and must be established
 * before ordinary activation; this constructor is not network access policy.
 * Host activation rechecks retained admission and held lease/path identity
 * before start and after readiness, without reacquisition or implicit takeover;
 * cleanup of the exact owned child remains allowed if authority validation fails.
 * Readiness spends one timeout on waiting for the exact procdesc child's UDP
 * binding, the caller's same-namespace probe, and a final binding observation.
 * This is a live snapshot, not exclusive socket/reply ownership or restart fencing.
 */
std::shared_ptr<NtpdDeploymentContext> CreateOwnedNtpdContext(
    NtpdOwnedPolicy policy, std::string* error);
}
