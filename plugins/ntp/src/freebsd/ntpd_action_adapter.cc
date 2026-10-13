// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Freeze ordered actions and preserve retryable shared compensation. */
#include "plugins/ntp/src/freebsd/ntpd_action_adapter.h"
#include "plugins/ntp/src/freebsd/ntpd_config.h"
#include "plugins/ntp/src/freebsd/ntpd_transaction.h"
#include <utility>
namespace dang::ntp {
namespace {
class ActionAdapter final : public NativeAdapter {
 public:
  ActionAdapter(AdapterDescriptor descriptor, std::unique_ptr<TimeService> service,
      std::string path, std::string prefix)
      : fallback_(CreateFailClosedAdapter(std::move(descriptor))), service_(std::move(service)),
        transaction_(*service_), path_(std::move(path)), prefix_(std::move(prefix)) {}
  const AdapterDescriptor& descriptor() const override { return fallback_->descriptor(); }
  bool ValidateConfig(const Config& proposed, std::string* error, std::string* path) override {
    std::string image;
    return RenderNtpdConfig(proposed, &image, error, path);
  }
  bool ApplyAction(const Config& before, const Config& proposed, const PlannedAction& action,
      AdapterCheckpoint* checkpoint, std::string* error, std::string* path) override {
    if (path) *path = ActionPath(action.id);
    if (!checkpoint || aborted_) return Fail("ntpd transaction is not applicable", error);
    std::string before_image, proposed_image;
    const auto plan = PlanChanges(before, proposed);
    if (next_ >= plan.size() || plan[next_] != action || checkpoint->applied ||
        !checkpoint->action_id.empty() || !checkpoint->before_image.empty())
      return Fail("ntpd action is out of order or checkpoint is not empty", error);
    if (!RenderNtpdConfig(before, &before_image, error, path) ||
        !RenderNtpdConfig(proposed, &proposed_image, error, path)) return false;
    if (bound_ && (plan != plan_ || before_image != before_ || proposed_image != proposed_))
      return Fail("ntpd transaction images or action plan changed after capture", error);
    if (!bound_) {
      plan_ = plan; before_ = std::move(before_image); proposed_ = std::move(proposed_image);
      checkpoints_.resize(plan.size()); undone_.resize(plan.size()); bound_ = true;
    }
    // Bind before any potentially mutating call. Even a failed Capture has a
    // recognized no-mutation undo, not a fabricated applied checkpoint.
    checkpoints_[next_] = checkpoint;
    checkpoint->action_id = action.id;
    checkpoint->before_image = "retained shared ntpd transaction";
    rollback_next_ = next_ + 1;
    if (!captured_) {
      if (!transaction_.Capture(path_, error)) { aborted_ = true; return false; }
      captured_ = true;
    }
    bool ok = true;
    if (!stopped_) { ok = transaction_.Stop(error); stopped_ = ok; }
    if (ok && !installed_ && action.id != "stop-ntp-for-reconfiguration") {
      const auto image = proposed.present ? prefix_ + proposed_ : std::string{};
      ok = transaction_.Install(image, error); installed_ = ok;
    }
    if (ok && (action.id == "enable-ntp" || action.id == "restart-ntp-after-reconfiguration"))
      ok = transaction_.Activate(error);
    if (!ok) { aborted_ = true; return false; }
    checkpoint->applied = true; ++next_;
    return true;
  }
  bool RollbackAction(const Config& before, const Config& proposed, const PlannedAction& action,
      AdapterCheckpoint* checkpoint, std::string* error, std::string* path) override {
    if (path) *path = ActionPath(action.id);
    // Verify the immutable logical identity too: accepting a copied id/applied
    // flag from an unrelated checkpoint must not undo a different transaction.
    std::string a, b;
    if (!bound_ || !checkpoint || !RenderNtpdConfig(before, &a, error, path) ||
        !RenderNtpdConfig(proposed, &b, error, path) ||
        PlanChanges(before, proposed) != plan_ || a != before_ || b != proposed_)
      return Fail("ntpd rollback does not match its captured transaction", error);
    std::size_t index = 0;
    while (index < checkpoints_.size() && checkpoints_[index] != checkpoint) ++index;
    if (index == checkpoints_.size() || plan_[index] != action ||
        checkpoint->action_id != action.id)
      return Fail("ntpd rollback checkpoint is not owned by this action", error);
    if (undone_[index]) return true;
    if (rollback_next_ != index + 1)
      return Fail("ntpd rollback must follow reverse action order", error);
    aborted_ = true;
    if (!restored_) {
      if (captured_ && !transaction_.Rollback(error)) return false;
      restored_ = true;
    }
    checkpoint->applied = false; checkpoint->before_image.clear();
    undone_[index] = true; --rollback_next_;
    return true;
  }
  bool OperationalXml(std::string* xml, std::string* error, std::string* path) override {
    // No config mirror is presented as daemon observations. Native operational
    // queries/schema projection must be implemented before opening this gate.
    return fallback_->OperationalXml(xml, error, path);
  }
 private:
  bool Fail(const char* text, std::string* error) { if (error) *error = text; return false; }
  std::unique_ptr<NativeAdapter> fallback_;
  std::unique_ptr<TimeService> service_;
  NtpdTransaction transaction_;
  std::string path_, prefix_, before_, proposed_;
  std::vector<PlannedAction> plan_;
  std::vector<AdapterCheckpoint*> checkpoints_;
  std::vector<bool> undone_;
  std::size_t next_ = 0, rollback_next_ = 0;
  bool bound_ = false, captured_ = false, stopped_ = false, installed_ = false;
  bool aborted_ = false, restored_ = false;
};
}
std::unique_ptr<NativeAdapter> CreateNtpdActionAdapter(AdapterDescriptor descriptor,
    std::unique_ptr<TimeService> service, std::string path, std::string prefix) {
  if (!service || path.find('\0') != std::string::npos || prefix.find('\0') != std::string::npos)
    return nullptr;
  return std::make_unique<ActionAdapter>(std::move(descriptor), std::move(service),
                                         std::move(path), std::move(prefix));
}
}  // namespace dang::ntp
