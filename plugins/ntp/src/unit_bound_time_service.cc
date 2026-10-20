// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Canonical unit identity brackets lifecycle without implicit takeover. */
#include "plugins/ntp/src/unit_bound_time_service.h"
#include "plugins/common/systemd_unit.h"
namespace dang::ntp {
namespace {
bool Fail(const char* text, std::string* error) { if (error) *error = text; return false; }
class Bound final : public TimeService {
 public:
  Bound(std::string unit, UnitTimeOperations operations) : unit_(std::move(unit)), ops_(std::move(operations)) {}
  bool Active(bool* active, std::string* error) override {
    if (error) error->clear();
    if (!active) return Fail("missing unit-bound activity output", error);
    *active = false;
    bool observed = false;
    if (!Identity(error) || !ops_.observe(unit_, &observed, error) || !Identity(error)) return false;
    *active = observed; return true;
  }
  bool SetActive(bool active, std::string* error) override {
    if (error) error->clear();
    return Identity(error) && ops_.change(unit_, active, error) && Identity(error);
  }
 private:
  bool Identity(std::string* error) {
    std::string canonical;
    if (!ops_.canonical(unit_, &canonical, error)) return false;
    return canonical == unit_ || Fail("declared systemd service is not the canonical owned unit", error);
  }
  const std::string unit_;
  UnitTimeOperations ops_;
};
}
std::unique_ptr<TimeService> CreateUnitBoundTimeService(std::string unit,
    UnitTimeOperations operations, std::string* error) {
  if (error) error->clear();
  if (!native::ValidSystemdFenceUnit(unit) || !operations.canonical || !operations.observe || !operations.change) {
    Fail("unit-bound time service requires exact name and complete operations", error); return nullptr;
  }
  return std::make_unique<Bound>(std::move(unit), std::move(operations));
}
std::unique_ptr<TimeService> CreateUnitBoundSystemdAuthorityTimeService(
    SystemdTimeAuthorityPolicy policy, std::string* error) {
  if (!ValidateSystemdTimeAuthorityPolicy(policy, error)) return nullptr;
#if defined(__linux__)
  UnitTimeOperations operations{
    .canonical = native::SystemdCanonicalService,
    .observe = native::SystemdUnitActive,
    .change = [](std::string_view unit, bool active, std::string* diagnostic) {
      return native::ChangeSystemdUnit(unit,
          active ? native::UnitOperation::kStart : native::UnitOperation::kStop, diagnostic);
    }};
  auto lifecycle = CreateUnitBoundTimeService(policy.owned_unit, std::move(operations), error);
  if (!lifecycle) return nullptr;
  return CreateSystemdAuthorityTimeService(std::move(lifecycle), std::move(policy), error);
#else
  Fail("native unit-bound time authority requires Linux", error); return nullptr;
#endif
}
}
