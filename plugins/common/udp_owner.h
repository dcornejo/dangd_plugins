// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Read-only UDP binding snapshots attributed to a pinned child. */
#pragma once
#include "plugins/common/process_launch.h"
#include <cstdint>
namespace dang::native {
/** Canonical numeric address and bound port, not a reply attribution token. */
struct UdpBinding { std::string address; std::uint16_t port = 0; };
/** Read IPv4/IPv6 UDP binding snapshots for an exact live retained process.
 * Caller serializes descriptor lifetime. PID is obtained from the descriptor
 * (FreeBSD procdesc or Linux genuine pidfd fdinfo), checked against the launch
 * record, and used only for read-only metadata enumeration. FreeBSD uses bounded
 * sysctl descriptor records. Linux bounds enumeration to 4096 descriptors and
 * duplicates from the retained pidfd using pidfd_getfd, then queries socket
 * type/domain/protocol/binding without reading data or changing shared flags.
 * Linux requires a trusted procfs view, pidfd_getfd support and kernel ptrace
 * inspection permission; denial/churn fails closed without command or
 * /proc/net/udp fallback. Bounds limit metadata/descriptor counts, not kernel
 * scheduling or syscall wall-clock delays.
 * Output is cleared on failure; unsupported platforms fail closed. Bounded
 * allocation/retries refuse malformed or unavailable kernel metadata. Liveness
 * is checked before/after, but ownership can change immediately after a snapshot.
 * Linux temporary duplicates briefly extend underlying socket/file lifetimes;
 * all are closed before return and never handed to the caller. The borrowed
 * process descriptor is not closed, reaped or adopted. Native descriptor checks
 * may use signal zero (no delivered/mutating signal), never termination signals.
 * This does not establish exclusive binding, identify responders, prevent
 * SO_REUSEPORT, assign a network-namespace identity to addresses, fence competing
 * services or restart an old process. This is provenance, not reservation.
 */
[[nodiscard]] bool ReadOwnedUdpBindings(const LaunchedProcess& child,
    std::vector<UdpBinding>* bindings, std::string* error);
/** Match exact IPv4/IPv6 loopback or same-family wildcard at a positive port.
 * Only canonical 127.0.0.1/::1 expectations are accepted. Wildcard matching
 * proves a bound socket covers loopback, not isolation or exclusive ownership.
 */
[[nodiscard]] bool HasLoopbackUdpBinding(const std::vector<UdpBinding>& bindings,
    const std::string& address, std::uint16_t port);
}
