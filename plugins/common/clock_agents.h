// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Read-only known clock-agent exclusion; not exclusive authority proof. */
#pragma once
#include <functional>
#include <span>
#include <string>
#include <vector>
#include <sys/types.h>
#include "plugins/common/process_launch.h"
namespace dang::native {
/** Kernel-observed identity for exclusion/diagnostics, never signaling authority. */
struct ClockProcess {
  std::string name;
  pid_t pid = 0;
  int jail = 0;
};
/** Fail closed on recognized host clock agents or unverified jail authority.
 * A jailed agent is ignored only after actual clock-denial verification; unknown
 * processes are not proof that no clock setter exists. No PID is ever signaled.
 * The optional injected verifier is for pure tests, not a privilege bypass.
 */
bool RefuseKnownClockAgents(std::span<const ClockProcess> processes,
    const std::function<bool(int, std::string*)>& denied_jail, std::string* error);
/** Bounded native FreeBSD process snapshot; empty output on failure.
 * Requires unjailed root for host-wide visibility. Retries growth at most three
 * times and checks ABI/record sizes. Unsupported platforms fail closed.
 */
bool ReadHostClockProcesses(std::vector<ClockProcess>* processes, std::string* error);
/** Snapshot other processes while excluding only an exact live owned child.
 * An empty {-1,-1} launch record excludes nothing. Otherwise FreeBSD pdgetpid
 * must match the supplied record; liveness brackets the host-wide snapshot and
 * exactly one matching kernel process is required. No name-based exemption or
 * unchecked PID is accepted. Output is cleared on any failure. Caller serializes
 * descriptor lifetime, retains ownership, and separately trusts the executable.
 * This is read-only visibility, not process signaling or future restart fencing.
 */
bool ReadOtherHostClockProcesses(const LaunchedProcess& owned,
    std::vector<ClockProcess>* processes, std::string* error);
/** Snapshot exclusion using native process/jail APIs, never service CLI/shell.
 * Does not disable services, reserve endpoints, fence future restarts, detect
 * renamed/custom setters or replace administrator authority admission. A
 * retained OS-agent/endpoint exclusion policy remains separately required.
 */
bool CheckHostClockAgents(std::string* error);
/** Repeat known-agent veto while allowing only the exact retained owned child.
 * All other recognized agents still require native verified clock denial.
 * Unsupported inspection, exited/forged child authority or missing records
 * fail closed. No automatic stop/adoption or continuous exclusion is supplied.
 */
bool CheckHostClockAgents(const LaunchedProcess& owned, std::string* error);
}
