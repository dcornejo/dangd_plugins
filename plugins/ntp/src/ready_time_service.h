// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Readiness acknowledgement composed with an owned time service. */
#pragma once
#include <functional>
#include "plugins/ntp/src/ntp_readiness.h"
#include "plugins/ntp/src/time_service.h"

namespace dang::ntp {
/**
 * Decorate an independently trusted lifecycle with bounded NTP readiness.
 *
 * Active observes lifecycle activity only, not synchronization/readiness. This
 * preserves the pre-transaction activity of an unready daemon for compensation.
 * SetActive(true) requires acknowledged lifecycle start, a correlated loopback
 * response, and a final active observation. SetActive(false) requires observed
 * inactivity and never waits for UDP. A failed start/probe can leave a daemon
 * running: the transaction must explicitly stop it before restoring files.
 * No automatic restart/stop, configuration mutation, or clock adjustment occurs.
 *
 * The borrowed lifecycle outlives this object and enforces process/deployment
 * ownership; this decorator cannot bind UDP replies to a process descriptor.
 * The endpoint must belong exclusively to that deployment, never a guessed
 * default host daemon. Calls are serialized by the caller. Snapshot checks
 * cannot eliminate process exit immediately after successful acknowledgement.
 * This is in-memory composition, not adoption or durable crash recovery.
 */
class ReadyTimeService final : public TimeService {
 public:
  /** Injectable probe permits deterministic tests without a real time daemon. */
  using Probe = std::function<bool(const std::string&, std::uint16_t,
      std::chrono::milliseconds, NtpReadiness*, std::string*)>;
  ReadyTimeService(TimeService& lifecycle, std::string address,
                   std::uint16_t port, std::chrono::milliseconds timeout,
                   Probe probe = ProbeLocalNtp);
  bool Active(bool* active, std::string* error) override;
  bool SetActive(bool active, std::string* error) override;
 private:
  bool Valid(std::string* error) const;
  TimeService& lifecycle_;
  std::string address_;
  std::uint16_t port_;
  std::chrono::milliseconds timeout_;
  Probe probe_;
};
}  // namespace dang::ntp
