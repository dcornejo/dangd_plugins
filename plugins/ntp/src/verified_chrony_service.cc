// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Snapshot execution checks without automatic takeover or recovery. */
#include "plugins/ntp/src/verified_chrony_service.h"
#include "plugins/ntp/src/unit_bound_time_service.h"
#include "plugins/common/process_cgroup.h"
#include <filesystem>
#include <algorithm>
#include <thread>
#if defined(__linux__)
#include "plugins/ntp/src/chrony_deployment.h"
#include "plugins/ntp/src/chrony_preflight.h"
#include "plugins/ntp/src/linux/chrony_process.h"
#include "plugins/common/trusted_path.h"
#include <unistd.h>
#endif
namespace dang::ntp {
namespace {
bool Fail(const char* text, std::string* error) { if (error) *error = text; return false; }
bool Path(const std::string& text) {
  const std::filesystem::path path(text);
  return !text.empty() && text.back() != '/' && text.find_first_of("\t\n\r ") == std::string::npos &&
      text.find('\0') == std::string::npos && path.is_absolute() && path.lexically_normal() == path;
}
class Verified final : public TimeService {
 public:
  Verified(std::unique_ptr<TimeService> service, ChronyExecutionPolicy policy, ChronyExecutionChecks checks)
      : service_(std::move(service)), policy_(std::move(policy)), checks_(std::move(checks)) {}
  bool Active(bool* active, std::string* error) override {
    if (error) error->clear();
    if (!active) return Fail("missing verified chrony activity output", error);
    *active = false; bool observed = false;
    if (!service_->Active(&observed, error)) return false;
    // Canonical inactive observation is sufficient to confirm explicit cleanup.
    // Active processes still require complete file/metadata/process attestation.
    if (observed && (!Preflight(error) || !Process(error))) return false;
    if (!observed && !ReleaseInactive(error)) return false;
    *active = observed; return true;
  }
  bool SetActive(bool active, std::string* error) override {
    if (error) error->clear();
    if (!active) {
      if (!service_->SetActive(false, error)) return false;
      bool observed = true;
      if (!service_->Active(&observed, error)) return false;
      if (observed) return Fail("chrony stop did not acknowledge inactivity", error);
      return ReleaseInactive(error);
    }
    // A retained identity must still match before any further start request.
    // Exit/replacement requires explicit stop or independently observed inactivity.
    if (!Preflight(error) || (identity_ && !Process(error))) return false;
    return service_->SetActive(true, error) && Process(error);
  }
  bool ProbeOwned(const std::string& address, std::uint16_t port,
      std::chrono::milliseconds timeout, NtpReadiness* result,
      const ReadyTimeService::Probe& probe, std::string* error) {
    if (result) *result = {};
    if (!result) return Fail("missing owned readiness output", error);
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    const auto remaining = [&] {
      return std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
    };
    for (;;) {
      if (remaining().count() <= 0) return Fail("owned readiness binding wait exceeded budget", error);
      bool bound = false;
      if (!Binding(address, port, &bound, error)) return false;
      if (bound) break;
      // Type=exec acknowledges exec, not socket setup. Retry only a successful
      // inspection with an absent binding; permission/churn/identity errors do
      // not turn into another capture, start or protocol probe.
      const auto delay = std::min(remaining(), std::chrono::milliseconds(5));
      if (delay.count() > 0) std::this_thread::sleep_for(delay);
    }
    const auto budget = remaining();
    if (budget.count() <= 0) return Fail("owned readiness inspection exceeded budget", error);
    NtpReadiness response;
    if (!probe(address, port, budget, &response, error)) return false;
    bool bound = false;
    if (!Binding(address, port, &bound, error)) return false;
    if (!bound) return Fail("owned process lost readiness UDP binding", error);
    if (remaining().count() <= 0) return Fail("owned readiness probe exceeded budget", error);
    *result = response;
    return true;
  }
 private:
  bool Binding(const std::string& address, std::uint16_t port, bool* bound, std::string* error) {
    *bound = false;
    if (!Process(error)) return false;
    std::vector<native::UdpBinding> bindings;
    if (!identity_->ReadUdpBindings(&bindings, error) || !Process(error)) return false;
    *bound = native::HasLoopbackUdpBinding(bindings, address, port);
    return true;
  }
  bool ReleaseInactive(std::string* error) {
    if (identity_) {
      bool exited = false;
      if (!identity_->Exited(&exited, error)) return false;
      if (!exited) return Fail("inactive chrony service retains a live process", error);
      identity_.reset();
    }
    return true;
  }
  bool Snapshot(ChronyExecutionSnapshot* snapshot, std::string* error) {
    return checks_.snapshot(snapshot, error) && ValidateChronyExecutionSnapshot(policy_, *snapshot, error);
  }
  bool Preflight(std::string* error) {
    ChronyExecutionSnapshot snapshot;
    return checks_.files(error) && Snapshot(&snapshot, error);
  }
  bool Process(std::string* error) {
    ChronyExecutionSnapshot before, after;
    if (!Snapshot(&before, error)) return false;
    if (!before.unit.main_pid) return Fail("verified chrony has no live main process", error);
    if (!identity_) identity_ = checks_.process(before.unit.main_pid, before.unit.control_group, error);
    if (!identity_) return false;
    if (!identity_->Verify(before.unit.main_pid, before.unit.control_group, error) || !Snapshot(&after, error)) return false;
    if (before.unit.main_pid != after.unit.main_pid) return Fail("chrony MainPID changed during attestation", error);
    return before.unit.control_group == after.unit.control_group || Fail("chrony service cgroup changed during attestation", error);
  }
  std::unique_ptr<TimeService> service_;
  const ChronyExecutionPolicy policy_;
  ChronyExecutionChecks checks_;
  // Destroy the token before inspection dependencies and the lifecycle owner.
  std::unique_ptr<native::ProcessIdentity> identity_;
};
}
bool ValidateChronyExecutionPolicy(const ChronyExecutionPolicy& policy, std::string* error) {
  if (error) error->clear();
  if (!native::ValidSystemdFenceUnit(policy.unit) || !Path(policy.root) || policy.root == "/" ||
      !Path(policy.binary) || !Path(policy.definition) ||
      std::filesystem::path(policy.definition).filename() != policy.unit ||
      (policy.clock != ChronyClockMode::kClockDenied && policy.clock != ChronyClockMode::kHostDiscipline) ||
      (policy.type != ChronyUnitType::kNotify && policy.type != ChronyUnitType::kExec))
    return Fail("invalid explicit chrony deployment/clock policy", error);
  return true;
}
std::vector<std::string> ChronyExecutionArguments(const ChronyExecutionPolicy& policy) {
  std::vector<std::string> arguments{policy.binary, "-n"};
  if (policy.clock == ChronyClockMode::kClockDenied) arguments.push_back("-x");
  arguments.insert(arguments.end(), {"-u", "root", "-f", policy.root + "/main.conf"});
  return arguments;
}
bool ValidateChronyExecutionSnapshot(const ChronyExecutionPolicy& policy,
    const ChronyExecutionSnapshot& snapshot, std::string* error) {
  if (!ValidateChronyExecutionPolicy(policy, error)) return false;
  const auto& unit = snapshot.unit;
  if (unit.main_pid && !native::ValidUnifiedCgroupPath(unit.control_group))
    return Fail("live chrony service lacks a valid non-root cgroup", error);
  const bool time = (unit.capability_bounding_set & (std::uint64_t{1} << 25)) != 0;
  const char* type = policy.type == ChronyUnitType::kNotify ? "notify" : "exec";
  if (unit.fragment_path != policy.definition || unit.type != type ||
      (!unit.user.empty() && unit.user != "root") || (!unit.group.empty() && unit.group != "root") ||
      unit.restart != "no" || !unit.no_new_privileges || unit.auxiliary_commands || unit.drop_ins ||
      unit.environment || unit.filesystem_override || unit.privileged_start_flags ||
      time != (policy.clock == ChronyClockMode::kHostDiscipline))
    return Fail("chrony unit does not match explicit execution/clock policy", error);
  if (snapshot.commands.size() != 1 || snapshot.commands[0].ignore_failure ||
      snapshot.commands[0].executable != policy.binary ||
      snapshot.commands[0].arguments != ChronyExecutionArguments(policy))
    return Fail("chrony command does not match fixed executable/arguments", error);
  return true;
}
namespace {
std::unique_ptr<Verified> MakeVerified(std::unique_ptr<TimeService> service,
    ChronyExecutionPolicy policy, ChronyExecutionChecks checks, std::string* error) {
  if (!ValidateChronyExecutionPolicy(policy, error)) return nullptr;
  if (!service || !checks.files || !checks.snapshot || !checks.process) {
    Fail("verified chrony requires lifecycle and complete inspection authority", error); return nullptr;
  }
  return std::make_unique<Verified>(std::move(service), std::move(policy), std::move(checks));
}
std::unique_ptr<TimeService> OwnedReady(std::unique_ptr<Verified> verified,
    TimeReadinessPolicy readiness, ReadyTimeService::Probe probe, std::string* error) {
  if (!verified) return nullptr;
  auto* observer = verified.get();
  // CreateReadyTimeService owns verified and destroys this borrowing callback
  // first. The callback never escapes or forms a shared-ownership cycle.
  auto guarded_probe = [observer, probe=std::move(probe)](const auto& address, auto port,
      auto timeout, auto* result, auto* diagnostic) {
    return observer->ProbeOwned(address, port, timeout, result, probe, diagnostic);
  };
  return CreateReadyTimeService(std::move(verified), std::move(readiness), std::move(guarded_probe), error);
}
}
std::unique_ptr<TimeService> CreateVerifiedChronyTimeService(std::unique_ptr<TimeService> service,
    ChronyExecutionPolicy policy, ChronyExecutionChecks checks, std::string* error) {
  return MakeVerified(std::move(service), std::move(policy), std::move(checks), error);
}
std::unique_ptr<TimeService> CreateVerifiedReadyChronyTimeService(std::unique_ptr<TimeService> service,
    ChronyExecutionPolicy policy, ChronyExecutionChecks checks, TimeReadinessPolicy readiness,
    ReadyTimeService::Probe probe, std::string* error) {
  if (!ValidateTimeReadinessPolicy(readiness, error)) return nullptr;
  if (!probe) { Fail("verified readiness requires an explicit endpoint probe", error); return nullptr; }
  return OwnedReady(MakeVerified(std::move(service), std::move(policy), std::move(checks), error),
      std::move(readiness), std::move(probe), error);
}
namespace {
bool MatchingAuthority(const ChronyExecutionPolicy& policy,
    const SystemdTimeAuthorityPolicy& authority, std::string* error) {
  if (!ValidateChronyExecutionPolicy(policy, error) || !ValidateSystemdTimeAuthorityPolicy(authority, error))
    return false;
  if (policy.unit != authority.owned_unit) {
    return Fail("chrony execution and authority units disagree", error);
  }
  return true;
}
std::unique_ptr<Verified> NativeExecution(ChronyExecutionPolicy policy, std::string* error) {
#if defined(__linux__)
  auto lifecycle = CreateUnitBoundTimeService(policy.unit, {
      .canonical = native::SystemdCanonicalService, .observe = native::SystemdUnitActive,
      .change = [](std::string_view unit, bool active, std::string* diagnostic) {
        return native::ChangeSystemdUnit(unit, active ? native::UnitOperation::kStart : native::UnitOperation::kStop, diagnostic);
      }}, error);
  ChronyExecutionChecks checks{
    .files = [policy](std::string* diagnostic) {
      const bool temporary = policy.clock == ChronyClockMode::kClockDenied;
      const int directory = native::OpenTrustedDirectory(policy.root, 0, temporary, diagnostic);
      if (directory < 0) return false;
      close(directory);
      const int executable = native::OpenTrustedExecutable(policy.binary, 0, temporary, diagnostic);
      if (executable < 0) return false;
      close(executable);
      std::string wrapper;
      // Use the restricted, deployment-local wrapper grammar in both clock
      // modes. This does not deny clock privileges; -x and unit policy do that.
      return ValidateChronyTree(policy.root, 0, &wrapper, diagnostic) &&
          ValidateChronyWrapper(wrapper, policy.root + "/managed.conf", true, diagnostic) &&
          ValidateChronyDefinition(policy.definition, 0, diagnostic);
    },
    .snapshot = [policy](ChronyExecutionSnapshot* snapshot, std::string* diagnostic) {
      std::string canonical;
      if (!native::SystemdCanonicalService(policy.unit, &canonical, diagnostic)) return false;
      if (canonical != policy.unit) return Fail("chrony deployment unit is not canonical", diagnostic);
      return native::SystemdUnitPolicy(policy.unit, &snapshot->unit, diagnostic) &&
             native::SystemdExecStart(policy.unit, &snapshot->commands, diagnostic);
    },
    .process = [policy](std::uint32_t pid, const std::string& cgroup, std::string* diagnostic) {
      // Fixed root execution profile: all UID/GID slots are zero and there are
      // no supplementary groups. A primary GID is not necessarily present in
      // /proc's Groups record; even an additional root group must be refused.
      return PinChronyProcess(pid, policy.binary, ChronyExecutionArguments(policy), {0, 0, {}}, cgroup, diagnostic);
    }};
  return MakeVerified(std::move(lifecycle), std::move(policy), std::move(checks), error);
#else
  (void)policy;
  Fail("native verified chrony lifecycle requires Linux", error); return nullptr;
#endif
}
}
std::unique_ptr<TimeService> CreateNativeVerifiedChronyTimeService(ChronyExecutionPolicy policy,
    SystemdTimeAuthorityPolicy authority, std::string* error) {
  if (!MatchingAuthority(policy, authority, error)) return nullptr;
  auto verified = NativeExecution(std::move(policy), error);
  if (!verified) return nullptr;
  return CreateSystemdAuthorityTimeService(std::move(verified), std::move(authority), error);
}
std::unique_ptr<TimeService> CreateNativeReadyChronyTimeService(ChronyExecutionPolicy policy,
    SystemdTimeAuthorityPolicy authority, TimeReadinessPolicy readiness,
    ReadyTimeService::Probe probe, std::string* error) {
  if (!MatchingAuthority(policy, authority, error) || !ValidateTimeReadinessPolicy(readiness, error))
    return nullptr;
  if (!probe) { Fail("chrony readiness requires an explicit owned-endpoint probe", error); return nullptr; }
  auto verified = NativeExecution(std::move(policy), error);
  if (!verified) return nullptr;
  auto ready = OwnedReady(std::move(verified), std::move(readiness), std::move(probe), error);
  if (!ready) return nullptr;
  return CreateSystemdAuthorityTimeService(std::move(ready), std::move(authority), error);
}
}
