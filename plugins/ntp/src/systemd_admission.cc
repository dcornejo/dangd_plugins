// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Frozen service-mask admission and native activation-guard composition. */
#include "plugins/ntp/src/systemd_admission.h"
#include "plugins/common/systemd_unit.h"
#include <algorithm>
namespace dang::ntp {
namespace {
bool Fail(const char* text, std::string* error) { if (error) *error = text; return false; }
}
bool ValidateSystemdTimeAuthorityPolicy(const SystemdTimeAuthorityPolicy& policy, std::string* error) {
  if (error) error->clear();
  if (!native::ValidSystemdFenceUnit(policy.owned_unit) || policy.competing_units.empty() ||
      policy.competing_units.size() > 16 || !policy.authority_owner || !policy.admit_host_clock ||
      policy.timeout.count() < 1 || policy.timeout > std::chrono::seconds(30))
    return Fail("systemd time authority requires owned/competing units, retained admission and bounded budget", error);
  std::vector<std::string_view> seen;
  for (const auto& unit : policy.competing_units) {
    if (!native::ValidSystemdFenceUnit(unit) || unit == policy.owned_unit ||
        std::find(seen.begin(), seen.end(), unit) != seen.end())
      return Fail("systemd time authority has invalid, duplicate or self-conflicting units", error);
    seen.push_back(unit);
  }
  return true;
}
AuthorityTimeService::Check CreateSystemdTimeAuthorityCheck(SystemdTimeAuthorityPolicy policy,
    SystemdMaskInspector inspect, std::string* error) {
  if (!ValidateSystemdTimeAuthorityPolicy(policy, error)) return {};
  if (!inspect) { Fail("missing systemd mask inspector", error); return {}; }
  return [policy = std::move(policy), inspect = std::move(inspect)](std::string* diagnostic) {
    if (diagnostic) diagnostic->clear();
    const auto deadline = std::chrono::steady_clock::now() + policy.timeout;
    auto admit = [&]() {
      if (diagnostic) diagnostic->clear();
      if (policy.admit_host_clock(diagnostic)) return true;
      if (diagnostic && diagnostic->empty()) *diagnostic = "additional host clock authority refused";
      return false;
    };
    if (!admit()) return false;
    for (const auto& unit : policy.competing_units) {
      const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
          deadline - std::chrono::steady_clock::now());
      if (remaining.count() < 1) return Fail("systemd time authority budget expired", diagnostic);
      if (diagnostic) diagnostic->clear();
      if (!inspect(unit, remaining, diagnostic)) {
        if (diagnostic) *diagnostic = "competing service " + unit + ": " +
            (diagnostic->empty() ? "persistent inhibition refused" : *diagnostic);
        return false;
      }
    }
    if (std::chrono::steady_clock::now() >= deadline)
      return Fail("systemd time authority budget expired", diagnostic);
    if (!admit()) return false;
    return std::chrono::steady_clock::now() < deadline ||
           Fail("systemd time authority budget expired", diagnostic);
  };
}
std::unique_ptr<TimeService> CreateSystemdAuthorityTimeService(std::unique_ptr<TimeService> service,
    SystemdTimeAuthorityPolicy policy, std::string* error) {
  if (error) error->clear();
  if (!service) { Fail("missing systemd authority-guarded time service", error); return nullptr; }
  if (!ValidateSystemdTimeAuthorityPolicy(policy, error)) return nullptr;
#if defined(__linux__)
  auto check = CreateSystemdTimeAuthorityCheck(std::move(policy),
      [](std::string_view unit, std::chrono::milliseconds budget, std::string* diagnostic) {
        return native::SystemdUnitStartInhibited(unit, budget, diagnostic);
      }, error);
  if (!check) return nullptr;
  return std::make_unique<AuthorityTimeService>(std::move(service), std::move(check));
#else
  Fail("native systemd time authority requires Linux", error); return nullptr;
#endif
}
}
