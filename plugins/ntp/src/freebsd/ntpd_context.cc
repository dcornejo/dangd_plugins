// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Retain unresolved compensation separately from prepared handles. */
#include "plugins/ntp/src/freebsd/ntpd_context.h"
#include "plugins/ntp/src/freebsd/ntpd_config.h"
#include <mutex>
#include <utility>
namespace dang::ntp {
namespace {
bool Fail(const char* text, std::string* error) { if (error) *error = text; return false; }
class BorrowedService final : public TimeService {
 public:
  explicit BorrowedService(TimeService& service) : service_(service) {}
  bool Active(bool* active, std::string* error) override { return service_.Active(active, error); }
  bool SetActive(bool active, std::string* error) override { return service_.SetActive(active, error); }
 private:
  TimeService& service_;
};
struct Record {
  Config before, proposed;
  std::vector<PlannedAction> actions;
  std::vector<AdapterCheckpoint> checkpoints;
  std::unique_ptr<NativeAdapter> adapter;
  std::size_t next = 0;
  bool failed = false;
};
}
struct NtpdContextState {
  // Reverse member destruction releases adapter/checkpoints, then the service,
  // then its resource bundle. Never allow a borrowed fd/record/probe to die first.
  std::shared_ptr<void> dependency_owner;
  std::unique_ptr<TimeService> lifecycle;
  std::string path, prefix;
  mutable std::mutex mutex;
  std::unique_ptr<Record> record;
  bool claimed = false;
};
namespace {
bool Undo(NtpdContextState& state, std::string* error, std::string* path) {
  auto& record = *state.record;
  // Once compensation starts, accepting/continuing the forward transaction is
  // forbidden even if every earlier forward action had been acknowledged.
  // Failed rollback must never be reinterpreted as a successful commit.
  record.failed = true;
  for (std::size_t i = record.actions.size(); i > 0; --i) {
    auto& checkpoint = record.checkpoints[i-1];
    // Only actions actually attempted have a bound action id. Failed Capture
    // and failed native actions still have a recognized internal undo token.
    if (checkpoint.action_id.empty() || checkpoint.before_image.empty()) continue;
    if (!record.adapter->RollbackAction(record.before, record.proposed,
          record.actions[i-1], &checkpoint, error, path)) return false;
  }
  state.record.reset(); state.claimed = false;
  return true;
}
}
NtpdPreparedLease::NtpdPreparedLease(std::shared_ptr<NtpdContextState> state)
    : state_(std::move(state)), actions_(state_->record->actions) {}
NtpdPreparedLease::~NtpdPreparedLease() {
  std::lock_guard lock(state_->mutex);
  if (released_) return;
  state_->claimed = false;
  bool attempted = false;
  for (const auto& checkpoint : state_->record->checkpoints)
    attempted = attempted || !checkpoint.action_id.empty();
  if (!attempted) state_->record.reset();  // Unused preparation never mutated.
  // Otherwise retain the entire adapter/before-image, never silently compensate
  // or interpret dropped handles as a successful commit/rollback.
}
const std::vector<PlannedAction>& NtpdPreparedLease::actions() const {
  return actions_;
}
bool NtpdPreparedLease::ApplyNext(std::string* error, std::string* path) {
  std::lock_guard lock(state_->mutex);
  if (released_ || !state_->record) return Fail("ntpd lease is released", error);
  auto& record = *state_->record;
  if (record.failed || record.next >= record.actions.size())
    return Fail("ntpd lease has no applicable next action", error);
  const bool ok = record.adapter->ApplyAction(record.before, record.proposed,
      record.actions[record.next], &record.checkpoints[record.next], error, path);
  if (ok) ++record.next;
  else record.failed = true;
  return ok;
}
bool NtpdPreparedLease::Complete(std::string* error) {
  std::lock_guard lock(state_->mutex);
  if (released_ || !state_->record) return Fail("ntpd lease is released", error);
  const auto& record = *state_->record;
  if (record.failed || record.next != record.actions.size())
    return Fail("ntpd lease cannot complete before all actions are acknowledged", error);
  state_->record.reset(); state_->claimed = false; released_ = true;
  return true;
}
bool NtpdPreparedLease::Rollback(std::string* error, std::string* path) {
  std::lock_guard lock(state_->mutex);
  if (released_) return true;
  if (!Undo(*state_, error, path)) return false;
  released_ = true; return true;
}
bool NtpdPreparedLease::RetainRecovery(std::string* error) {
  std::lock_guard lock(state_->mutex);
  // Consult handle-local terminal state first: an old handle must never touch
  // a newer record installed after explicit recovery completed.
  if (recovery_transferred_) return true;
  if (released_ || !state_->record)
    return Fail("ntpd lease cannot transfer recovery after completion or compensation", error);
  bool attempted = false;
  for (const auto& checkpoint : state_->record->checkpoints)
    attempted = attempted || !checkpoint.action_id.empty();
  if (!attempted) return Fail("ntpd unused lease has no recovery work to retain", error);
  state_->record->failed = true;
  state_->claimed = false;
  recovery_transferred_ = true;
  released_ = true;
  return true;
}
bool NtpdPreparedLease::CopyCheckpoint(std::size_t index, AdapterCheckpoint* output) const {
  std::lock_guard lock(state_->mutex);
  if (released_ || !state_->record || !output || index >= state_->record->checkpoints.size()) return false;
  *output = state_->record->checkpoints[index];
  return true;
}
NtpdDeploymentContext::NtpdDeploymentContext(std::unique_ptr<TimeService> service,
    std::string path, std::string prefix, std::shared_ptr<void> dependency_owner)
    : state_(std::make_shared<NtpdContextState>()) {
  state_->dependency_owner = std::move(dependency_owner);
  state_->lifecycle = std::move(service); state_->path = std::move(path); state_->prefix = std::move(prefix);
}
std::unique_ptr<NtpdPreparedLease> NtpdDeploymentContext::Prepare(const Config& before,
    const Config& proposed, std::string* error, std::string* path) {
  std::lock_guard lock(state_->mutex);
  if (path) *path = "/ietf-ntp:ntp";
  if (state_->record) { Fail("ntpd deployment already has a transaction or pending recovery", error); return nullptr; }
  if (!state_->lifecycle || !before.authentication_keys.empty() || !proposed.authentication_keys.empty()) {
    Fail("ntpd deployment lifecycle is missing or authentication is unsupported", error); return nullptr;
  }
  std::string image;
  if (!RenderNtpdConfig(before, &image, error, path) || !RenderNtpdConfig(proposed, &image, error, path)) return nullptr;
  auto record = std::make_unique<Record>();
  record->adapter = CreateNtpdActionAdapter({}, std::make_unique<BorrowedService>(*state_->lifecycle), state_->path, state_->prefix);
  if (!record->adapter) { Fail("invalid ntpd deployment path/policy", error); return nullptr; }
  record->before = before; record->proposed = proposed;
  record->actions = PlanChanges(before, proposed); record->checkpoints.resize(record->actions.size());
  state_->record = std::move(record); state_->claimed = true;
  return std::unique_ptr<NtpdPreparedLease>(new NtpdPreparedLease(state_));
}
bool NtpdDeploymentContext::Recover(std::string* error, std::string* path) {
  std::lock_guard lock(state_->mutex);
  if (state_->claimed) return Fail("ntpd recovery requires release of the active lease", error);
  if (!state_->record) return true;
  return Undo(*state_, error, path);
}
bool NtpdDeploymentContext::ObserveActive(bool* active, std::string* error) {
  std::lock_guard lock(state_->mutex);
  if (!active) return Fail("missing ntpd activity output", error);
  *active = false;
  if (state_->record || !state_->lifecycle) return Fail("ntpd deployment is busy or unavailable", error);
  return state_->lifecycle->Active(active, error);
}
bool NtpdDeploymentContext::Shutdown(std::string* error) {
  std::lock_guard lock(state_->mutex);
  if (state_->record || !state_->lifecycle) return Fail("ntpd shutdown requires resolved deployment leases", error);
  bool active = true;
  return state_->lifecycle->SetActive(false, error) && state_->lifecycle->Active(&active, error) &&
      (!active || Fail("ntpd shutdown was not observed", error));
}
bool NtpdDeploymentContext::recovery_pending() const {
  std::lock_guard lock(state_->mutex);
  return state_->record && !state_->claimed;
}
namespace {
/** Prepared adapter borrows no checkpoint authority from the host handle.
 * The deployment's stable record performs native work; host checkpoints are
 * acknowledgement mirrors only. Compensation reverses the entire shared native
 * transaction once, then acknowledges remaining host actions in reverse order.
 */
class ContextAdapter final : public NativeAdapter {
 public:
  ContextAdapter(std::shared_ptr<NtpdDeploymentContext> owner,
      std::unique_ptr<NtpdPreparedLease> lease, std::string before, std::string proposed)
      : owner_(std::move(owner)), lease_(std::move(lease)), before_(std::move(before)),
        proposed_(std::move(proposed)), bindings_(lease_->actions().size(), nullptr) {}
  const AdapterDescriptor& descriptor() const override { return descriptor_; }
  bool ValidateConfig(const Config& proposed, std::string* error, std::string* path) override {
    std::string image;
    return RenderNtpdConfig(proposed, &image, error, path) &&
        (image == proposed_ || Fail("ntpd proposal differs from deployment lease", error));
  }
  bool ApplyAction(const Config& before, const Config& proposed, const PlannedAction& action,
      AdapterCheckpoint* checkpoint, std::string* error, std::string* path) override {
    if (path) *path = ActionPath(action.id);
    std::string image;
    if (!RenderNtpdConfig(before, &image, error, path) || image != before_ ||
        !ValidateConfig(proposed, error, path)) return Fail("ntpd frozen snapshots changed", error);
    if (!checkpoint || failed_ || rolled_back_ || !lease_ || next_ >= bindings_.size() ||
        lease_->actions()[next_].id != action.id || !checkpoint->action_id.empty() ||
        !checkpoint->before_image.empty() || checkpoint->applied)
      return Fail("ntpd context action order or checkpoint is invalid", error);
    bindings_[next_] = checkpoint;
    const bool ok = lease_->ApplyNext(error, path);
    // Include a failed attempt: it may already own native compensation state.
    if (!lease_->CopyCheckpoint(next_, checkpoint)) return Fail("ntpd checkpoint copy failed", error);
    ++next_; failed_ = !ok;
    return ok;
  }
  bool RollbackAction(const Config&, const Config&, const PlannedAction& action,
      AdapterCheckpoint* checkpoint, std::string* error, std::string* path) override {
    if (path) *path = ActionPath(action.id);
    if (!checkpoint || !lease_) return Fail("ntpd context rollback lease is missing", error);
    std::size_t index = bindings_.size();
    for (std::size_t i = 0; i < bindings_.size(); ++i)
      if (lease_->actions()[i].id == action.id) { index = i; break; }
    if (index == bindings_.size()) return Fail("ntpd rollback action is unknown", error);
    if (!bindings_[index])
      return checkpoint->action_id.empty() && checkpoint->before_image.empty() && !checkpoint->applied;
    if (bindings_[index] != checkpoint || checkpoint->action_id != action.id)
      return Fail("ntpd rollback checkpoint binding changed", error);
    if (index >= next_ && checkpoint->before_image.empty() && !checkpoint->applied) return true;
    if (next_ != index + 1) return Fail("ntpd rollback requires reverse action order", error);
    failed_ = true;
    if (!rolled_back_ && !lease_->Rollback(error, path)) return false;
    rolled_back_ = true;
    checkpoint->before_image.clear(); checkpoint->applied = false; --next_;
    return true;
  }
  bool FinishPrepared(PreparedDisposition outcome, bool unresolved, std::string* error) override {
    if (!lease_) return Fail("ntpd context lease already finalized", error);
    if (outcome == PreparedDisposition::kAccepted) return lease_->Complete(error);
    if (outcome == PreparedDisposition::kAborted && unresolved)
      return Fail("ntpd abort requires completed compensation", error);
    if (!rolled_back_ && next_ != 0) {
      if (outcome != PreparedDisposition::kRecoveryRequired)
        return Fail("ntpd attempted lease requires recovery handoff", error);
      return lease_->RetainRecovery(error);
    }
    // Unused or already compensated leases: destruction is bookkeeping only.
    lease_.reset(); return true;
  }
  bool OperationalXml(std::string*, std::string* error, std::string* path) override {
    if (path) *path = "/ietf-ntp:ntp";
    return Fail("ntpd context has no semantic operational readback", error);
  }
 private:
  // Lease dies first, handing abandoned authority to the still-live owner.
  std::shared_ptr<NtpdDeploymentContext> owner_;
  std::unique_ptr<NtpdPreparedLease> lease_;
  std::string before_, proposed_;
  std::vector<AdapterCheckpoint*> bindings_;
  std::size_t next_ = 0;
  bool failed_ = false, rolled_back_ = false;
  AdapterDescriptor descriptor_{Platform::kFreeBsd, Daemon::kNtpd, "freebsd", "ntpd", true, false};
};
}
std::unique_ptr<NativeAdapter> CreateNtpdContextAdapter(
    std::shared_ptr<NtpdDeploymentContext> owner, const Config& before,
    const Config& proposed, std::string* error, std::string* path) {
  if (path) *path = "/ietf-ntp:ntp";
  if (!owner) { Fail("ntpd persistent deployment owner is missing", error); return nullptr; }
  std::string before_image, proposed_image;
  if (!RenderNtpdConfig(before, &before_image, error, path) ||
      !RenderNtpdConfig(proposed, &proposed_image, error, path)) return nullptr;
  auto lease = owner->Prepare(before, proposed, error, path);
  if (!lease) return nullptr;
  return std::make_unique<ContextAdapter>(std::move(owner), std::move(lease),
      std::move(before_image), std::move(proposed_image));
}
}  // namespace dang::ntp
