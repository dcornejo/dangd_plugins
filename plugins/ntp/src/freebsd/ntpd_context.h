// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Persistent deployment controller and exclusive prepared-action lease. */
#pragma once
#include "plugins/ntp/src/freebsd/ntpd_action_adapter.h"
namespace dang::ntp {
struct NtpdContextState;
/** Prepared lease over a deployment-owned checkpoint, not daemon ownership.
 * Apply/undo use immutable snapshots and stable internal checkpoint addresses.
 * Complete explicitly accepts a fully acknowledged forward operation; it does
 * not persist dangd's datastore and must be called only after the caller's own
 * commit decision. Rollback finishes compensation and releases the lease.
 * Destruction never changes host state. Unfinished mutated leases are retained
 * by the context for explicit Recover; the caller's checkpoint storage may die.
 */
class NtpdPreparedLease {
 public:
  ~NtpdPreparedLease();
  NtpdPreparedLease(const NtpdPreparedLease&) = delete;
  NtpdPreparedLease& operator=(const NtpdPreparedLease&) = delete;
  /** Immutable plan remains readable even after Complete/Rollback. */
  const std::vector<PlannedAction>& actions() const;
  /** Apply one next action; any failure permanently closes forward progress. */
  bool ApplyNext(std::string* error, std::string* error_path);
  /** Accept acknowledged changes after the caller's commit/persistence decision. */
  bool Complete(std::string* error);
  /** Reverse applied/failed stages; failure retains ownership for explicit retry. */
  bool Rollback(std::string* error, std::string* error_path);
  /**
   * Explicit bookkeeping-only handoff of attempted work to the deployment.
   *
   * This is the primitive a registered provider can use before acknowledging
   * RECOVERY_REQUIRED. It releases the exclusive claim, not the native record:
   * snapshots, adapter, checkpoints and dependency owner remain pinned until
   * explicit Recover succeeds. No service/file/probe operation occurs here.
   * An unused lease is refused (use an unused-abort path instead). Repeating a
   * successful handoff is harmless, including after recovery/new preparation;
   * completed or compensated leases cannot be reclassified as recovery work.
   * The caller must keep the deployment owner alive after releasing this handle.
   */
  bool RetainRecovery(std::string* error);
  /** Copy an internal checkpoint after an attempted action, never native I/O.
   * Does not lend the internal address or permit caller mutation of authority.
   * Refuses released leases and out-of-range indices.
   */
  bool CopyCheckpoint(std::size_t index, AdapterCheckpoint* output) const;
 private:
  friend class NtpdDeploymentContext;
  explicit NtpdPreparedLease(std::shared_ptr<NtpdContextState> state);
  std::shared_ptr<NtpdContextState> state_;
  const std::vector<PlannedAction> actions_;
  bool released_ = false;
  bool recovery_transferred_ = false;
};
/** Plugin-local long-lived lifecycle controller, with one exclusive lease.
 * Owns the supplied service object and pending native before-image beyond
 * prepared-transaction release. The optional dependency_owner is a strong
 * lifetime anchor for the caller's executable/process/jail/probe resource
 * bundle. It is retained across leases/recovery and destroyed after the service
 * object. Without an anchor, every borrowed dependency must separately outlive
 * the context. An anchor proves storage lifetime only, not endpoint exclusivity,
 * trust, shutdown policy, or safe module unloading; native resources still need
 * explicit observed shutdown before the final owner is destroyed.
 * Native deployment trust and exclusive endpoint ownership remain caller policy.
 * Service/probe callbacks must not reenter the context; its mutex is held across
 * synchronous native calls. Destruction cannot race calls on the same handle.
 * Read observation/shutdown refuses active or abandoned recovery leases rather
 * than publishing transitional state. Recover is explicit and retryable.
 * No timeout automatically kills a daemon or discards its before-image.
 *
 * The registered deployment owner must retain this context until explicit
 * Shutdown and all leases/recovery are resolved. Final object destruction does
 * not stop a daemon: this is not adoption, unload safety or durable crash
 * recovery. It is not automatically registered by the platform/ABI factory.
 */
class NtpdDeploymentContext {
 public:
  NtpdDeploymentContext(std::unique_ptr<TimeService> lifecycle,
      std::string configuration_path, std::string native_prefix = {},
      std::shared_ptr<void> dependency_owner = {});
  NtpdDeploymentContext(const NtpdDeploymentContext&) = delete;
  NtpdDeploymentContext& operator=(const NtpdDeploymentContext&) = delete;
  /** Validate/freeze snapshots without native mutation, refusing concurrent leases. */
  std::unique_ptr<NtpdPreparedLease> Prepare(const Config& before, const Config& proposed,
      std::string* error, std::string* error_path);
  /** Retry abandoned compensation; no-op if resolved, refused while claimed. */
  bool Recover(std::string* error, std::string* error_path);
  /** Lifecycle observation only, refused while configuration may be transitional. */
  bool ObserveActive(bool* active, std::string* error);
  /** Explicit observed stop after all transaction/recovery obligations resolve. */
  bool Shutdown(std::string* error);
  /** Whether a dropped or explicitly handed-off lease owns pending recovery. */
  bool recovery_pending() const;
 private:
  std::shared_ptr<NtpdContextState> state_;
};
/** Explicit dependency-injected adapter over an existing deployment owner.
 * Freezes one lease and maps generic native actions/outcomes onto it. Ordinary
 * platform selection does not invoke this factory. The shared context remains
 * caller-owned after prepared release and must outlive unresolved recovery.
 */
std::unique_ptr<NativeAdapter> CreateNtpdContextAdapter(
    std::shared_ptr<NtpdDeploymentContext> owner, const Config& before,
    const Config& proposed, std::string* error, std::string* error_path);
}  // namespace dang::ntp
