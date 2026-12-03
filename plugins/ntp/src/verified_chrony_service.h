// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit chronyd execution preflight and process-snapshot composition. */
#pragma once
#include "plugins/ntp/src/systemd_admission.h"
#include "plugins/common/systemd_unit.h"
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
 * reenter a deployment controller. Retain captured dependencies independently.
 */
struct ChronyExecutionChecks {
  std::function<bool(std::string*)> files;
  std::function<bool(ChronyExecutionSnapshot*, std::string*)> snapshot;
  // Receive the exact cgroup from the bracketing manager snapshot, never a
  // guessed path derived from the unit name or an independently cached value.
  std::function<bool(std::uint32_t, const std::string&, std::string*)> process;
};
/** Preflight before active observation/start, attest process against the exact
 * manager-reported cgroup, then require unchanged MainPID and cgroup metadata.
 * Stop bypasses file/execution preflight for compensation,
 * relying on the supplied lifecycle's independent exact-unit safeguards.
 * Output activity is false on failure; no automatic cleanup/retry/destructor I/O.
 * Post-start failure may leave activity changed and needs explicit compensation.
 * Inactive observation uses the independently trusted lifecycle only, so revoked
 * execution inputs cannot block confirmation of an explicit completed stop.
 */
std::unique_ptr<TimeService> CreateVerifiedChronyTimeService(std::unique_ptr<TimeService>,
    ChronyExecutionPolicy, ChronyExecutionChecks, std::string* error);
/** Explicit Linux factory over canonical unit-bound lifecycle and outer retained
 * systemd admission. Construction is validation-only. Native checks verify
 * root-owned files, restricted wrapper, unit command/policy and live executable
 * inode/exact argv/four UID/GID slots/exact supplementary groups with pidfd,
 * plus user/active-PID namespace equality with the trusted inspector thread.
 * Exact cgroup-v2 membership must match the service's bracketing ControlGroup;
 * root, v1/hybrid and delegated descendant membership are not supported.
 * Observe/activate revalidate metadata;
 * no ordinary owner registration, implicit adoption or host-clock test occurs.
 * Process/definition checks are snapshots, not retained process authority or
 * atomic protection against privileged edits/PID replacement or later credential
 * changes. Inspector namespace provenance must be established independently;
 * namespace equality does not prove the initial host context. Manager/reader
 * cgroup views must be compatible; path equality is not retained kernel cgroup
 * identity or protection against migration/recreation. Mount/network namespace,
 * NTP readiness and state readback are not attested. Callers retain recovery
 * and explicit shutdown obligations.
 */
std::unique_ptr<TimeService> CreateNativeVerifiedChronyTimeService(ChronyExecutionPolicy,
    SystemdTimeAuthorityPolicy, std::string* error);
/** Own verified execution inside readiness, with systemd admission outside the
 * entire activation/probe/final-observation operation. No constructor I/O or
 * implicit compensation; failed final admission may leave a live daemon. Stop
 * and inactive confirmation bypass revoked execution/admission checks but retain
 * canonical unit safeguards. The mandatory trusted probe must retain and check
 * endpoint/process/namespace authority independently; no default guessed UDP
 * responder is supplied. Probe and admission budgets are separate, not a total
 * lifecycle deadline. Linux only; no ordinary owner registration or readback.
 */
std::unique_ptr<TimeService> CreateNativeReadyChronyTimeService(ChronyExecutionPolicy,
    SystemdTimeAuthorityPolicy, TimeReadinessPolicy, ReadyTimeService::Probe,
    std::string* error);
}
