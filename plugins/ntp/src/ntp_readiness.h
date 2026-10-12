// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Bounded, read-only local NTP endpoint readiness. */
#pragma once
#include <chrono>
#include <cstdint>
#include <string>

namespace dang::ntp {
/** Observations from one correlated NTPv4 response, not clock discipline. */
struct NtpReadiness {
  unsigned leap_indicator = 0;
  unsigned stratum = 0;
  bool synchronized = false;
};
/** Probe exactly 127.0.0.1 or ::1, with one unauthenticated NTPv4 request.
 * Timeout must be 1..30000ms. Output is cleared on failure. Only the base
 * 48-byte server response is supported; extensions/MACs and rejection
 * kiss-of-death responses fail closed. The sole stratum-zero exception is
 * LI=3 with INIT reference ID, base ntpd's unsynchronized startup response:
 * it acknowledges endpoint responsiveness, never usable time/synchronization.
 * Malformed or uncorrelated responses also fail closed.
 * An unsynchronized response is still endpoint readiness, not synchronization.
 * This does not establish daemon identity, installed configuration, source
 * reachability, or clock accuracy. Pair it with ownership/process checks before
 * acknowledging activation; it never sets the clock or retries a transaction.
 */
bool ProbeLocalNtp(const std::string& address, std::uint16_t port,
                   std::chrono::milliseconds timeout, NtpReadiness* result,
                   std::string* error);
}  // namespace dang::ntp
