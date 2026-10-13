// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Read-only UDP binding snapshots attributed to a pinned child. */
#pragma once
#include "plugins/common/process_launch.h"
#include <cstdint>
namespace dang::native {
/** Canonical numeric address and bound port, not a reply attribution token. */
struct UdpBinding { std::string address; std::uint16_t port = 0; };
/** Read FreeBSD descriptor metadata for the exact live procdesc child.
 * Caller serializes descriptor lifetime. PID is obtained from the descriptor
 * and checked against the launch record, used only for read-only sysctl queries.
 * Output is cleared on failure; unsupported platforms fail closed. Bounded
 * allocation/retries refuse malformed or unavailable kernel metadata. Liveness
 * is checked before/after, but the child can exit or unbind immediately later.
 * This does not establish exclusive binding, identify responders, prevent
 * SO_REUSEPORT, fence competing services, or adopt/restart an old process.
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
