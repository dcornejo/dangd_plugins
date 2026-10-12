// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_NTP_FREEBSD_NTPD_TRANSACTION_H_
#define DANG_PLUGINS_NTP_FREEBSD_NTPD_TRANSACTION_H_
#include "plugins/ntp/src/managed_file.h"
#include "plugins/ntp/src/time_service.h"
namespace dang::ntp {
/**
 * Reversible base-ntpd single-file update over an observed-state service.
 *
 * Capture retains original bytes/metadata and initial service state without
 * mutation. Apply requires acknowledged stop before replacing/removing the
 * file; an empty fragment denotes removal and leaves the daemon stopped.
 * Start/stop failures can have changed the native state. Compensation therefore
 * confirms stopped state again, restores bytes/metadata, then restores initial
 * activity. Failed file restoration leaves the service stopped; a failed
 * service-state restoration may have changed activity and must be retried.
 * Both retain recovery checkpoints; outside edits are refused by ManagedFile.
 *
 * The service outlives this object. Destruction never mutates the host.
 * Callers must retain recovery checkpoints until rollback is acknowledged.
 * This is synchronous transaction compensation, not durable crash recovery
 * or ntpd deployment trust/lifecycle implementation. Authentication files
 * require a separate multi-file transaction before that feature can be enabled.
 * Fragment input must already have passed RenderNtpdConfig validation; this
 * coordinator preserves transaction semantics, not daemon configuration syntax.
 */
class NtpdTransaction {
 public:
  explicit NtpdTransaction(TimeService& service, int (*sync)(int) = nullptr)
      : service_(service), file_(sync) {}
  /** Capture once; failed capture is invalid and never permits mutation. */
  bool Capture(const std::string& path, std::string* error);
  /** Stop/install/start one validated image, compensating failures. */
  bool Apply(const std::string& fragment, std::string* error);
  /** Acknowledge stopped state before any dependency-ordered file action. */
  bool Stop(std::string* error);
  /** Install once while stopped; empty input removes the managed file. */
  bool Install(const std::string& fragment, std::string* error);
  /** Activate only after nonempty installation; reject skipped/replayed steps. */
  bool Activate(std::string* error);
  /** Restore once or retry incomplete compensation; success is idempotent. */
  bool Rollback(std::string* error);
  /** Full forward operation is acknowledged, including removal while stopped. */
  bool applied() const { return state_ == State::kApplied; }
  /** In-memory recovery state must be retained until rollback succeeds. */
  bool recovery_pending() const { return state_ == State::kRecoveryPending; }
 private:
  enum class State { kNew, kInvalid, kCaptured, kStopped, kInstalled, kApplied,
                     kRecoveryPending, kRestored };
  bool Compensate(std::string* error);
  bool Abort(const std::string& failure, std::string* error);
  TimeService& service_;
  ManagedFile file_;
  State state_ = State::kNew;
  bool initially_active_ = false;
  bool file_attempted_ = false;
};
}  // namespace dang::ntp
#endif
