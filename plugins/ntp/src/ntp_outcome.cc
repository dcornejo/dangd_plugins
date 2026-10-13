// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Refuse silent loss of unresolved native state on ABI release. */
#include "plugins/ntp/src/ntp_outcome.h"
namespace dang::ntp {
bool PreparedOutcomeState::Acknowledge(std::uint32_t outcome, bool validated,
    std::span<const PlannedAction> actions,
    std::span<const AdapterCheckpoint> checkpoints,
    std::string* error, std::string* path, NativeAdapter* owner) {
  if (path) *path = "/ietf-ntp:ntp";
  auto fail = [&](const char* text) { if (error) *error = text; return false; };
  if (outcome < DANG_PREPARED_ACCEPTED_V1 || outcome > DANG_PREPARED_RECOVERY_REQUIRED_V1)
    return fail("invalid NTP prepared outcome");
  if (outcome_ && outcome_ != outcome) return fail("NTP prepared outcome cannot change on retry");
  outcome_ = outcome; // Even refused acknowledgement must not alter the decision.
  if (acknowledged_) return true;
  if (actions.size() != checkpoints.size()) return fail("NTP checkpoint plan is incomplete");
  if (outcome == DANG_PREPARED_ACCEPTED_V1 && (!validated || rollback_started_))
    return fail("NTP acceptance requires validation and no compensation attempt");
  bool unresolved = false;
  for (std::size_t i = 0; i < actions.size(); ++i) {
    const auto& checkpoint = checkpoints[i];
    if (path) *path = ActionPath(actions[i].id);
    if (!checkpoint.action_id.empty() && checkpoint.action_id != actions[i].id)
      return fail("NTP checkpoint identity does not match the frozen action plan");
    if (outcome == DANG_PREPARED_ACCEPTED_V1) {
      if (!checkpoint.applied || checkpoint.action_id != actions[i].id)
        return fail("NTP acceptance requires every native action acknowledgement");
    } else if (checkpoint.applied || !checkpoint.before_image.empty()) {
      unresolved = true;
    }
  }
  // Verify every checkpoint before transferring any authority. Acknowledgement
  // is recorded only after the adapter's bookkeeping handoff succeeds.
  if (owner) {
    const auto disposition = outcome == DANG_PREPARED_ACCEPTED_V1
        ? PreparedDisposition::kAccepted : outcome == DANG_PREPARED_ABORTED_V1
        ? PreparedDisposition::kAborted : PreparedDisposition::kRecoveryRequired;
    if (!owner->FinishPrepared(disposition, unresolved, error)) return false;
  } else if (unresolved) {
    return fail("NTP native recovery remains unresolved; no registered recovery owner");
  }
  acknowledged_ = true;
  return true;
}
}  // namespace dang::ntp
