// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit provider-local systemd admission; no dangd special cases. */
#pragma once
#include "plugins/ntp/src/authority_time_service.h"
#include <chrono>
#include <string_view>
#include <vector>
namespace dang::ntp {
/** Trusted deployment policy, not YANG XML or environment-derived unit names.
 * Caller reviews the complete competing-unit/alias set; no distribution defaults
 * or discovery completeness is inferred. Additional read-only admission must
 * establish clock, process, endpoint and retained cooperative authority beyond
 * named-unit masks, tolerate the owned service already active, and never perform
 * migration/takeover. authority_owner pins its dependencies across recovery.
 * owned_unit prevents literal self-conflict; it does not bind an arbitrary
 * TimeService object to that unit. Trusted lifecycle/bootstrap policy must prove
 * exact owned-unit/process identity and readiness independently.
 * The separate unit-bound native factory constructs the lifecycle from this
 * name and checks canonical identity; it still does not attest executable/PID.
 */
struct SystemdTimeAuthorityPolicy {
  std::string owned_unit;
  std::vector<std::string> competing_units;
  std::shared_ptr<void> authority_owner;
  AuthorityTimeService::Check admit_host_clock;
  std::chrono::milliseconds timeout{5000};
};
/** Pure checks: 1..16 distinct exact competing service names, none equal to
 * owned_unit, retained authority/admission and 1..30000 ms budget. No callbacks.
 */
bool ValidateSystemdTimeAuthorityPolicy(const SystemdTimeAuthorityPolicy&, std::string* error);
/** Inspection injection for portable policy tests/trusted composition only.
 * Must verify persistent mask + masked loaded state + stable inactivity,
 * honor the remaining budget and be read-only. This is not an untrusted bypass.
 */
using SystemdMaskInspector = std::function<bool(std::string_view,
    std::chrono::milliseconds, std::string*)>;
/** Freeze validated policy and inspection callbacks without invoking them.
 * Each invocation checks additional authority, all units in one budget, then
 * additional authority again. Late replies cannot acknowledge admission, but
 * callbacks/kernel operations cannot be preempted. No check silently repairs
 * masks or leases. Caller serializes calls and prevents context reentry/cycles.
 */
AuthorityTimeService::Check CreateSystemdTimeAuthorityCheck(SystemdTimeAuthorityPolicy,
    SystemdMaskInspector, std::string* error);
/** Explicit Linux native composition over caller-owned trusted lifecycle and
 * readiness. Uses the shared D-Bus inspector, never starts/probes at construction.
 * Refuses non-Linux, missing service or invalid policy. The returned guard owns
 * the lifecycle but never stops it on destruction; caller retains recovery and
 * explicit shutdown obligations. Not ordinary module registration, service
 * migration, global clock exclusion, endpoint reservation or crash recovery.
 */
std::unique_ptr<TimeService> CreateSystemdAuthorityTimeService(std::unique_ptr<TimeService>,
    SystemdTimeAuthorityPolicy, std::string* error);
}
