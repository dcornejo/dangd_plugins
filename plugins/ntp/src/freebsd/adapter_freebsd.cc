// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0

/** @file Selects base ntpd as the sole FreeBSD RFC 9249 daemon contract. */

#include <memory>
#include <utility>

#include "plugins/ntp/src/ntp_adapter.h"
#include "plugins/ntp/src/freebsd/ntpd_config.h"

namespace dang::ntp {
namespace {
/** Validate exact native semantics; retain closed lifecycle/readback gates.
 * The explicit CreateNtpdActionAdapter now implements verified staging and
 * compensation over a caller-supplied lifecycle, including live isolated tests.
 * This automatic factory still lacks a registered deployment lifetime, trusted
 * endpoint selection and operational readback. Never invent a per-transaction
 * owner for a daemon that must outlive the prepared transaction, or advertise
 * production readiness merely because the lower-level adapter is tested.
 */
class NtpdAdapter final : public NativeAdapter {
 public:
  explicit NtpdAdapter(AdapterDescriptor descriptor)
      : fallback_(CreateFailClosedAdapter(std::move(descriptor))) {}
  const AdapterDescriptor& descriptor() const override {
    return fallback_->descriptor();
  }
  bool ValidateConfig(const Config& proposed, std::string* error,
                      std::string* error_path) override {
    std::string fragment;
    return RenderNtpdConfig(proposed, &fragment, error, error_path);
  }
  bool ApplyAction(const Config& before, const Config& proposed,
                   const PlannedAction& action, AdapterCheckpoint* checkpoint,
                   std::string* error, std::string* error_path) override {
    return fallback_->ApplyAction(before, proposed, action, checkpoint, error,
                                  error_path);
  }
  bool RollbackAction(const Config& before, const Config& proposed,
                      const PlannedAction& action, AdapterCheckpoint* checkpoint,
                      std::string* error, std::string* error_path) override {
    return fallback_->RollbackAction(before, proposed, action, checkpoint, error,
                                     error_path);
  }
  bool OperationalXml(std::string* xml, std::string* error,
                      std::string* error_path) override {
    return fallback_->OperationalXml(xml, error, error_path);
  }
 private:
  std::unique_ptr<NativeAdapter> fallback_;
};
}  // namespace

Platform NativePlatform() { return Platform::kFreeBsd; }

std::unique_ptr<NativeAdapter> CreatePlatformAdapter(
    AdapterDescriptor descriptor) {
  return std::make_unique<NtpdAdapter>(std::move(descriptor));
}

}  // namespace dang::ntp
