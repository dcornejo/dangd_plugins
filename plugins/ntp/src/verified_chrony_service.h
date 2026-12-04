// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit chronyd execution preflight and process-snapshot composition. */
#pragma once
#include "plugins/ntp/src/systemd_admission.h"
#include "plugins/common/systemd_unit.h"
#include "plugins/common/process_identity.h"
#include "plugins/ntp/src/ready_time_service.h"
namespace dang::ntp {
/** Clock denial is test policy, never an implicit grant of host discipline. */
enum class ChronyClockMode { kClockDenied, kHostDiscipline };
/** Notify requires daemon notification support; exec only confirms execve.
 * Neither mode substitutes for protocol readiness/configuration readback.
 */
enum class ChronyUnitType { kNotify, kExec };
/** Trusted root-owned deployment, not model XML or environment overrides.
 * Strict argv always uses -n -u root -f <root>/main.conf, plus -x only in denied
 * mode. Host mode requires CAP_SYS_TIME in the unit bounding set; denied mode
 * requires its absence. Live credentials require UID/GID 0 in all four slots
 * and an exactly empty supplementary set. None proves complete privilege isolation.
 */
struct ChronyExecutionPolicy {
  std::string unit, root, binary, definition;
  ChronyClockMode clock = ChronyClockMode::kClockDenied;
  ChronyUnitType type = ChronyUnitType::kNotify;
};
struct ChronyExecutionSnapshot {
  native::UnitPolicy unit;
  std::vector<native::UnitCommand> commands;
};
/** Pure checks for exact unit, normalized paths and known clock/unit modes. */
bool ValidateChronyExecutionPolicy(const ChronyExecutionPolicy&, std::string* error);
/** Exact fixed argv for a validated policy. Does not execute or validate files. */
std::vector<std::string> ChronyExecutionArguments(const ChronyExecutionPolicy&);
/** Pure metadata refusal of wrappers/hooks/overrides, wrong privileges, unit
 * definition, command or credentials policy. No arguments/secrets in errors.
 */
bool ValidateChronyExecutionSnapshot(const ChronyExecutionPolicy&,
    const ChronyExecutionSnapshot&, std::string* error);
/** Trusted inspection injection for portable tests/composition. Files/snapshot/
 * process callbacks must be read-only, bounded by provider policy, and must not
 * reenter a deployment controller. The process callback returns an independently
 * owning identity token, not a one-shot success flag. Retain dependencies in
 * that token for its full lifetime; Verify and Exited have the same constraints.
 */
struct ChronyExecutionChecks {
  std::function<bool(std::string*)> files;
  std::function<bool(ChronyExecutionSnapshot*, std::string*)> snapshot;
  // Receive the exact cgroup from the bracketing manager snapshot, never a
  // guessed path derived from the unit name or an independently cached value.
  // Capture once per acknowledged active period. The returned identity must
  // retain that process and revalidate it through readiness/final observation.
  std::function<std::unique_ptr<native::ProcessIdentity>(std::uint32_t,
      const std::string&, std::string*)> process;
};
/** Preflight before active observation/start, pin and revalidate the original
 * process against the exact manager-reported cgroup, then require unchanged
 * MainPID and cgroup metadata. Keep the same token across readiness observations;
 * a held-token failure cannot trigger implicit capture of a replacement.
 * Stop bypasses file/execution preflight for compensation,
 * relying on the supplied lifecycle's independent exact-unit safeguards.
 * Output activity is false on failure; no automatic cleanup or retry. Destruction
 * releases descriptor/dependency storage only, never lifecycle/probe/recovery I/O.
 * Post-start failure may leave activity changed and needs explicit compensation.
 * Inactive observation bypasses revoked execution inputs but requires both
 * canonical lifecycle inactivity and original-process exit when a token exists.
 * Unknown exit/stop state retains the token. Only acknowledged inactivity/exit
 * releases it for a future capture; state changes after acknowledgement remain
 * outside this in-memory guard.
 */
std::unique_ptr<TimeService> CreateVerifiedChronyTimeService(std::unique_ptr<TimeService>,
    ChronyExecutionPolicy, ChronyExecutionChecks, std::string* error);
/** Compose verified execution and readiness with UDP provenance checks on the
 * same retained identity before/after the caller's mandatory protocol probe.
 * Missing bindings may be awaited within one shared steady-clock probe budget;
 * unreadable/unsupported identity or binding inspection refuses immediately.
 * Full process/manager metadata brackets each scan. No implicit stop/restart,
 * process reacquisition or default endpoint/namespace authority is supplied.
 * Binding snapshots are not reservation, exclusivity or response attribution.
 * The owned wrapper destroys its borrowing probe before the verified lifecycle.
 */
std::unique_ptr<TimeService> CreateVerifiedReadyChronyTimeService(std::unique_ptr<TimeService>,
    ChronyExecutionPolicy, ChronyExecutionChecks, TimeReadinessPolicy,
    ReadyTimeService::Probe, std::string* error);
/** Explicit Linux factory over canonical unit-bound lifecycle and outer retained
 * systemd admission. Construction is validation-only. Native checks verify
 * root-owned files, restricted wrapper, unit command/policy and live executable
 * inode/exact argv/four UID/GID slots/exact supplementary groups with pidfd,
 * plus user/active-PID namespace equality with the trusted inspector thread.
 * Exact cgroup-v2 membership must match the service's bracketing ControlGroup;
 * root, v1/hybrid and delegated descendant membership are not supported.
 * Observe/activate revalidate metadata;
 * no ordinary owner registration, implicit adoption or host-clock test occurs.
 * The process-instance pidfd/proc/executable identity persists through the active
 * period, but execution/definition checks remain snapshots, not an atomic fence
 * against privileged edits, same-process re-exec or later credential changes.
 * Initial manager-to-process association and inspector namespace provenance
 * must be established independently;
 * namespace equality does not prove the initial host context. Manager/reader
 * cgroup views must initially be compatible. The native token pins the genuine
 * cgroup-v2 root/leaf and reader namespace, refusing path recreation or namespace
 * drift; it does not establish atomic manager association or prevent migration.
 * The captured process network namespace is retained and checked for observed
 * drift around verification/socket inspection, but intended initial namespace
 * policy and socket-creation namespace/reply attribution remain independent.
 * Mount namespace, NTP readiness and state readback are not attested here.
 * Callers retain recovery and explicit shutdown obligations.
 */
std::unique_ptr<TimeService> CreateNativeVerifiedChronyTimeService(ChronyExecutionPolicy,
    SystemdTimeAuthorityPolicy, std::string* error);
/** Own verified execution inside readiness, with systemd admission outside the
 * entire activation/probe/final-observation operation. No constructor I/O or
 * implicit compensation; failed final admission may leave a live daemon. Stop
 * and inactive confirmation bypass revoked execution/admission checks but retain
 * canonical unit safeguards. The mandatory trusted probe must retain and check
 * endpoint/process/namespace authority independently; no default guessed UDP
 * responder is supplied. The retained Linux process identity must also own a
 * matching UDP binding before and after that probe. Only successful scans with
 * no binding retry; inspection failure refuses immediately. Binding wait, probe
 * and final scan share one steady-clock budget; the callback receives the time
 * remaining. Overruns refuse acknowledgement but calls cannot be preempted.
 * Lifecycle, final activity and admission checks have separate bounds, not a
 * total lifecycle deadline. Snapshots do not reserve/exclusively own endpoints
 * or attribute replies. Linux only; no ordinary owner registration or readback.
 */
std::unique_ptr<TimeService> CreateNativeReadyChronyTimeService(ChronyExecutionPolicy,
    SystemdTimeAuthorityPolicy, TimeReadinessPolicy, ReadyTimeService::Probe,
    std::string* error);
}
