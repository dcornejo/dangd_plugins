// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_NTP_CHRONY_TRANSACTION_H_
#define DANG_PLUGINS_NTP_CHRONY_TRANSACTION_H_
#include <string>

#include "plugins/ntp/src/chrony_files.h"
#include "plugins/ntp/src/time_service.h"

namespace dang::ntp {
/**
 * Service-bracketed chrony configuration transaction, independent of systemd.
 *
 * Capture reads service state and both files without mutation. Apply stops the
 * service, installs the pair, then activates only a present configuration.
 * Failure compensates in the same bounded calls used for explicit rollback:
 * acknowledge stopped state, restore files, restore initial service state.
 * If any compensation fails, retain recovery state and allow Rollback retries.
 * The referenced service must outlive the transaction. Destruction performs
 * no service/file changes; durable worker/host crash recovery is not provided.
 */
class ChronyTransaction {
 public:
  explicit ChronyTransaction(TimeService& service, int (*sync)(int) = nullptr)
      : service_(service), files_(sync) {}
  bool Capture(const std::string& fragment_path, const std::string& key_path,
               std::string* error);
  bool Apply(const ChronyConfigImage& image, std::string* error);
  /** Staged equivalents for dependency-ordered hardware actions. */
  bool Stop(std::string* error);
  bool Install(const ChronyConfigImage& image, std::string* error);
  bool Activate(std::string* error);
  bool Rollback(std::string* error);
  bool applied() const { return state_ == State::kApplied; }
  bool recovery_pending() const { return state_ == State::kRecoveryPending; }

 private:
  enum class State {
    kNew,
    kCaptured,
    kStopped,
    kInstalled,
    kApplied,
    kRecoveryPending,
    kRestored,
    kInvalid
  };
  bool Compensate(std::string* error);
  bool Abort(const std::string& failure, std::string* error);
  TimeService& service_;
  ChronyFiles files_;
  State state_ = State::kNew;
  bool initially_active_ = false;
  bool files_attempted_ = false;
};
}  // namespace dang::ntp
#endif  // DANG_PLUGINS_NTP_CHRONY_TRANSACTION_H_
