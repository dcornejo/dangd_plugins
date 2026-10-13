// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Bookkeeping-only ABI outcome guard for retained native checkpoints. */
#pragma once
#include <span>
#include "dangd/plugin_api.h"
#include "plugins/ntp/src/ntp_adapter.h"
namespace dang::ntp {
/** Freeze the first host decision, acknowledge only locally consistent state.
 * Does not invoke native apply/rollback, persist files or stop a service.
 * Unresolved recovery is refused unless a supplied adapter actually transfers
 * its record to a persistent owner. This guard never constructs/registers one.
 * Calls and checkpoint storage are serialized/owned by the prepared handle.
 */
class PreparedOutcomeState {
 public:
  bool Acknowledge(std::uint32_t outcome, bool validated,
      std::span<const PlannedAction> actions,
      std::span<const AdapterCheckpoint> checkpoints,
      std::string* error, std::string* path, NativeAdapter* owner = nullptr);
  bool CanApply() const { return outcome_ == 0 && !rollback_started_; }
  bool CanRollback() const { return !acknowledged_ && outcome_ != DANG_PREPARED_ACCEPTED_V1; }
  void RollbackStarted() { rollback_started_ = true; }
 private:
  std::uint32_t outcome_ = 0;
  bool rollback_started_ = false;
  bool acknowledged_ = false;
};
}  // namespace dang::ntp
