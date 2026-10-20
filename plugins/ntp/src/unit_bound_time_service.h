// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Bind native lifecycle calls to an explicit canonical service name. */
#pragma once
#include "plugins/ntp/src/systemd_admission.h"
namespace dang::ntp {
/** Read-only identity/observation and explicit lifecycle operations. All receive
 * the same immutable unit name. Injection is for trusted composition/portable
 * tests only, not an untrusted source of ownership claims. Captured dependencies
 * must outlive the returned service. No callback may reenter its controller.
 */
struct UnitTimeOperations {
  std::function<bool(std::string_view, std::string*, std::string*)> canonical;
  std::function<bool(std::string_view, bool*, std::string*)> observe;
  std::function<bool(std::string_view, bool, std::string*)> change;
};
/** Freeze unit and operations without calling them. Observation/change requires
 * canonical identity equal to the declared unit before and after delegation.
 * Reject alias redirection and clear stale activity on observation failure.
 * Failure after change can leave activity changed; compensation is explicit.
 * No destructor operation, automatic retry, alias adoption or process signaling.
 * Name snapshots are not atomic remapping fences or executable/PID authority.
 */
std::unique_ptr<TimeService> CreateUnitBoundTimeService(std::string unit,
    UnitTimeOperations, std::string* error);
/** Explicit Linux composition constructing native lifecycle from owned_unit,
 * rather than accepting an arbitrary TimeService. Attaches retained admission
 * from the existing policy factory. Refuses non-Linux and invalid policy before
 * callbacks/I/O. Stop bypasses revoked admission but still requires canonical
 * identity; if identity changes, cleanup refuses rather than stopping another
 * unit. Caller must separately validate executable, argv, credentials, process
 * and readiness and retain explicit recovery/shutdown. This factory acknowledges
 * systemd lifecycle, not NTP readiness or ordinary plugin registration.
 * Policy timeout covers admission scans only; canonical queries/native jobs
 * retain their existing method/job bounds, not one aggregate activation deadline.
 */
std::unique_ptr<TimeService> CreateUnitBoundSystemdAuthorityTimeService(
    SystemdTimeAuthorityPolicy, std::string* error);
}
