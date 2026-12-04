// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit chrony execution refusal and compensation hooks, no clocks. */
#include <gtest/gtest.h>
#include <thread>
#include "plugins/ntp/src/verified_chrony_service.h"
namespace dang::ntp {
namespace {
ChronyExecutionPolicy Policy() {
  return {.unit="owned.service", .root="/var/lib/dangd/ntp", .binary="/usr/sbin/chronyd",
          .definition="/etc/systemd/system/owned.service"};
}
ChronyExecutionSnapshot Snapshot(const ChronyExecutionPolicy& policy) {
  ChronyExecutionSnapshot snapshot;
  snapshot.unit.fragment_path = policy.definition;
  snapshot.unit.type = policy.type == ChronyUnitType::kNotify ? "notify" : "exec";
  snapshot.unit.restart = "no"; snapshot.unit.no_new_privileges = true; snapshot.unit.main_pid = 42;
  snapshot.unit.control_group = "/system.slice/owned.service";
  if (policy.clock == ChronyClockMode::kHostDiscipline) snapshot.unit.capability_bounding_set = std::uint64_t{1} << 25;
  snapshot.commands = {{policy.binary, ChronyExecutionArguments(policy), false}}; return snapshot;
}
struct State {
  bool active = false, files = true, process = true, metadata = true, readable = true, orphan = false, exit_readable = true;
  unsigned file_checks = 0, snapshots = 0, processes = 0, identities_destroyed = 0;
  std::vector<bool> requests;
  ChronyExecutionSnapshot snapshot = Snapshot(Policy());
  std::function<void()> during_process;
  bool sockets_readable = true, sockets_supported = true;
  unsigned socket_reads = 0;
  std::vector<native::UdpBinding> bindings{{"127.0.0.1", 123}};
  std::function<void()> during_socket_read;
};
class Identity final : public native::ProcessIdentity {
 public:
  Identity(std::shared_ptr<State> state, std::uint32_t pid, std::string cgroup)
      : state_(std::move(state)), pid_(pid), cgroup_(std::move(cgroup)) {}
  ~Identity() override { ++state_->identities_destroyed; }
  bool Verify(std::uint32_t pid, const std::string& cgroup, std::string* error) override {
    if (state_->during_process) state_->during_process();
    if (!state_->process) {
      if (error) *error = "process identity refused";
      return false;
    }
    if (pid != pid_ || cgroup != cgroup_) {
      if (error) *error = "retained process metadata changed";
      return false;
    }
    return true;
  }
  bool Exited(bool* exited, std::string* error) override {
    *exited = false;
    if (!state_->exit_readable) {
      if (error) *error = "process exit unavailable";
      return false;
    }
    *exited = !state_->active && !state_->orphan;
    return true;
  }
  bool ReadUdpBindings(std::vector<native::UdpBinding>* bindings, std::string* error) override {
    ++state_->socket_reads; bindings->clear();
    if (!state_->sockets_supported) return native::ProcessIdentity::ReadUdpBindings(bindings, error);
    if (!state_->sockets_readable) {
      if (error) *error = "socket inspection denied";
      return false;
    }
    *bindings = state_->bindings;
    if (state_->during_socket_read) state_->during_socket_read();
    return true;
  }
 private:
  std::shared_ptr<State> state_;
  const std::uint32_t pid_;
  const std::string cgroup_;
};
class Service final : public TimeService {
 public:
  explicit Service(std::shared_ptr<State> state) : state_(std::move(state)) {}
  bool Active(bool* active, std::string* error) override {
    if (!state_->readable) {
      if (error) *error = "owned lifecycle identity unavailable";
      return false;
    }
    *active = state_->active; return true;
  }
  bool SetActive(bool active, std::string*) override { state_->requests.push_back(active); state_->active = active; return true; }
 private:
  std::shared_ptr<State> state_;
};
ChronyExecutionChecks Checks(std::shared_ptr<State> state) {
  return {
    .files = [state](std::string* error) {
      ++state->file_checks;
      if (!state->files && error) *error = "file authority lost";
      return state->files;
    },
    .snapshot = [state](ChronyExecutionSnapshot* snapshot, std::string* error) {
      ++state->snapshots; *snapshot = state->snapshot;
      if (!state->metadata && error) *error = "metadata unavailable";
      return state->metadata;
    },
    .process = [state](std::uint32_t pid, const std::string& cgroup, std::string* error)
        -> std::unique_ptr<native::ProcessIdentity> {
      ++state->processes;
      EXPECT_EQ(pid, state->snapshot.unit.main_pid);
      EXPECT_EQ(cgroup, state->snapshot.unit.control_group);
      if (!state->process) {
        if (error) *error = "process identity refused";
        return nullptr;
      }
      return std::make_unique<Identity>(state, pid, cgroup);
    }};
}
TEST(VerifiedChrony, ConstructionIsPureAndInvalidPolicyRefusesBeforeChecks) {
  auto state = std::make_shared<State>(); std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  ASSERT_NE(service, nullptr); EXPECT_EQ(state->snapshots, 0U); EXPECT_EQ(state->file_checks, 0U);
  for (unsigned i = 0; i < 6; ++i) {
    auto policy = Policy();
    if (i == 0) policy.unit = "*.service";
    if (i == 1) policy.root = "/";
    if (i == 2) policy.binary += std::string("\0other", 6);
    if (i == 3) policy.definition = "/etc/systemd/system/different.service";
    if (i == 4) policy.clock = static_cast<ChronyClockMode>(99);
    if (i == 5) policy.type = static_cast<ChronyUnitType>(99);
    EXPECT_FALSE(ValidateChronyExecutionPolicy(policy, &error));
  }
  auto checks = Checks(state); checks.process = {};
  EXPECT_EQ(CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), checks, &error), nullptr);
  EXPECT_TRUE(state->requests.empty());
}
TEST(VerifiedChrony, ClockModesRequireExactPrivilegesAndArgumentsWithoutEchoingSecrets) {
  auto policy = Policy(); auto snapshot = Snapshot(policy); std::string error;
  EXPECT_TRUE(ValidateChronyExecutionSnapshot(policy, snapshot, &error));
  snapshot.unit.capability_bounding_set = std::uint64_t{1} << 25;
  EXPECT_FALSE(ValidateChronyExecutionSnapshot(policy, snapshot, &error));
  policy.clock = ChronyClockMode::kHostDiscipline; snapshot = Snapshot(policy);
  EXPECT_TRUE(ValidateChronyExecutionSnapshot(policy, snapshot, &error));
  snapshot.commands[0].arguments.push_back("private-secret");
  EXPECT_FALSE(ValidateChronyExecutionSnapshot(policy, snapshot, &error));
  EXPECT_EQ(error.find("private-secret"), std::string::npos);
}
TEST(VerifiedChrony, HooksCredentialsDefinitionsAndCommandOverridesFailClosed) {
  const auto policy = Policy(); std::string error;
  for (unsigned variation = 0; variation < 13; ++variation) {
    auto snapshot = Snapshot(policy); auto& unit = snapshot.unit;
    switch (variation) {
      case 0: unit.type = "simple"; break;
      case 1: unit.user = "unexpected"; break;
      case 2: unit.group = "unexpected"; break;
      case 3: unit.restart = "always"; break;
      case 4: unit.auxiliary_commands = true; break;
      case 5: unit.drop_ins = true; break;
      case 6: unit.environment = true; break;
      case 7: unit.filesystem_override = true; break;
      case 8: unit.privileged_start_flags = true; break;
      case 9: unit.no_new_privileges = false; break;
      case 10: unit.fragment_path = "/different.service"; break;
      case 11: snapshot.commands[0].ignore_failure = true; break;
      case 12: snapshot.commands.push_back(snapshot.commands[0]); break;
    }
    EXPECT_FALSE(ValidateChronyExecutionSnapshot(policy, snapshot, &error)) << variation;
  }
}
TEST(VerifiedChrony, ExecModeIsExplicitAndCannotSilentlyReplaceNotify) {
  auto policy = Policy(); auto snapshot = Snapshot(policy); std::string error;
  snapshot.unit.type = "exec";
  EXPECT_FALSE(ValidateChronyExecutionSnapshot(policy, snapshot, &error));
  policy.type = ChronyUnitType::kExec;
  EXPECT_TRUE(ValidateChronyExecutionSnapshot(policy, snapshot, &error));
  for (const auto* type : {"notify", "simple", "forking", "oneshot"}) {
    snapshot.unit.type = type;
    EXPECT_FALSE(ValidateChronyExecutionSnapshot(policy, snapshot, &error));
  }
  auto state = std::make_shared<State>(); state->snapshot = Snapshot(policy);
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), policy, Checks(state), &error);
  ASSERT_NE(service, nullptr);
  EXPECT_TRUE(service->SetActive(true, &error));
  EXPECT_EQ(state->processes, 1U);
  EXPECT_TRUE(service->SetActive(false, &error));
}
TEST(VerifiedChrony, BadPreflightNeverChangesLifecycleAndStopBypassesRevokedChecks) {
  auto state = std::make_shared<State>(); state->files = false; std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_TRUE(state->requests.empty()); EXPECT_EQ(state->snapshots, 0U);
  bool active = true;
  EXPECT_TRUE(service->Active(&active, &error)); EXPECT_FALSE(active); // Independently observed inactive.
  state->active = true;
  EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active); // Live daemon still needs files.
  EXPECT_TRUE(service->SetActive(false, &error)); EXPECT_EQ(state->requests, std::vector<bool>{false});
  EXPECT_TRUE(service->Active(&active, &error)); EXPECT_FALSE(active);
  state->files = true; state->snapshot.unit.type = "oneshot";
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_EQ(state->requests.size(), 1U);
}
TEST(VerifiedChrony, ActiveProcessIsAttestedAndPidChangeRetainsExplicitCleanup) {
  auto state = std::make_shared<State>(); std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  EXPECT_TRUE(service->SetActive(true, &error)); EXPECT_EQ(state->processes, 1U);
  bool active = false; EXPECT_TRUE(service->Active(&active, &error)); EXPECT_TRUE(active);
  state->during_process = [raw=state.get()] { raw->snapshot.unit.main_pid = 43; };
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_NE(error.find("MainPID changed"), std::string::npos);
  EXPECT_EQ(state->requests, (std::vector<bool>{true})); // Refused before another start.
  EXPECT_TRUE(service->SetActive(false, &error)); EXPECT_FALSE(state->active);
}
TEST(VerifiedChrony, InactiveObservationStillRequiresIndependentLifecycleAuthority) {
  auto state = std::make_shared<State>(); state->files = false; state->readable = false;
  std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  bool active = true;
  EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_EQ(error, "owned lifecycle identity unavailable"); EXPECT_EQ(state->file_checks, 0U);
  state->readable = true;
  EXPECT_TRUE(service->Active(&active, &error)); EXPECT_FALSE(active); EXPECT_EQ(state->file_checks, 0U);
  state->active = true;
  EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active); EXPECT_EQ(state->file_checks, 1U);
  EXPECT_TRUE(state->requests.empty());
}
TEST(VerifiedChrony, CgroupChangeDuringAttestationRefusesAndAllowsExplicitStop) {
  auto state = std::make_shared<State>(); std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  state->during_process = [raw=state.get()] { raw->snapshot.unit.control_group = "/system.slice/other.service"; };
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_EQ(error, "chrony service cgroup changed during attestation");
  state->during_process = {};
  state->snapshot.unit.control_group.clear();
  bool active = true;
  EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_TRUE(service->SetActive(false, &error)); EXPECT_FALSE(state->active);
  // Inactive cleanup does not need stale live-process membership metadata.
  EXPECT_TRUE(service->Active(&active, &error)); EXPECT_FALSE(active);
}
TEST(VerifiedChrony, LivePidRequiresNonRootCanonicalCgroupBeforeProcessInspection) {
  auto state = std::make_shared<State>(); state->active = true; std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  for (const auto* cgroup : {"", "/", "relative", "/system.slice/../owned.service"}) {
    state->snapshot.unit.control_group = cgroup;
    bool active = true;
    EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
  }
  EXPECT_EQ(state->processes, 0U);
  EXPECT_TRUE(service->SetActive(false, &error));
}
TEST(VerifiedChrony, MissingOrUnverifiedProcessCannotPublishActivityOrSuccess) {
  auto state = std::make_shared<State>(); state->active = true; std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  state->snapshot.unit.main_pid = 0;
  bool active = true; EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active); EXPECT_EQ(state->processes, 0U);
  state->snapshot.unit.main_pid = 42; state->process = false;
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_EQ(error, "process identity refused");
  EXPECT_TRUE(state->active); EXPECT_EQ(state->requests.size(), 1U);
  state->metadata = false; EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
}
TEST(VerifiedChrony, NativeFactoryRejectsUnitMismatchOrUnsupportedPlatformWithoutAdmission) {
  auto policy = Policy(); unsigned calls = 0; std::string error;
  SystemdTimeAuthorityPolicy authority{.owned_unit="different.service", .competing_units={"competing.service"},
      .authority_owner=std::make_shared<int>(1), .admit_host_clock=[&](std::string*) { ++calls; return true; }};
  EXPECT_EQ(CreateNativeVerifiedChronyTimeService(policy, authority, &error), nullptr);
#if !defined(__linux__)
  authority.owned_unit = policy.unit;
  EXPECT_EQ(CreateNativeVerifiedChronyTimeService(policy, authority, &error), nullptr);
#endif
  EXPECT_EQ(calls, 0U);
}
TEST(VerifiedChrony, IdentityIsReusedUntilAcknowledgedStopOrInactiveObservation) {
  auto state = std::make_shared<State>(); std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  ASSERT_TRUE(service->SetActive(true, &error));
  bool active = false;
  EXPECT_TRUE(service->Active(&active, &error)); EXPECT_TRUE(active);
  EXPECT_TRUE(service->SetActive(true, &error));
  EXPECT_EQ(state->processes, 1U); EXPECT_EQ(state->identities_destroyed, 0U);
  EXPECT_TRUE(service->SetActive(false, &error)); EXPECT_EQ(state->identities_destroyed, 1U);
  state->snapshot.unit.main_pid = 43;
  EXPECT_TRUE(service->SetActive(true, &error)); EXPECT_EQ(state->processes, 2U);
  state->active = false; state->files = false;
  EXPECT_TRUE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_EQ(state->identities_destroyed, 2U);
}
TEST(VerifiedChrony, LostIdentityRefusesFurtherStartWithoutImplicitReacquisition) {
  auto state = std::make_shared<State>(); std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  ASSERT_TRUE(service->SetActive(true, &error));
  state->process = false;
  bool active = true;
  EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_FALSE(service->SetActive(true, &error));
  EXPECT_EQ(state->requests, (std::vector<bool>{true}));
  EXPECT_EQ(state->processes, 1U); EXPECT_EQ(state->identities_destroyed, 0U);
  EXPECT_TRUE(service->SetActive(false, &error)); EXPECT_EQ(state->identities_destroyed, 1U);
  state->process = true; state->snapshot.unit.main_pid = 43;
  EXPECT_TRUE(service->SetActive(true, &error)); EXPECT_EQ(state->processes, 2U);
}
TEST(VerifiedChrony, UncertainStopRetainsIdentityUntilIndependentInactiveObservation) {
  auto state = std::make_shared<State>(); std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  ASSERT_TRUE(service->SetActive(true, &error));
  state->readable = false;
  EXPECT_FALSE(service->SetActive(false, &error)); EXPECT_EQ(state->identities_destroyed, 0U);
  state->readable = true;
  bool active = true;
  EXPECT_TRUE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_EQ(state->identities_destroyed, 1U);
}
TEST(VerifiedChrony, DestructionReleasesIdentityWithoutStoppingTheService) {
  auto state = std::make_shared<State>(); std::string error;
  {
    auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
    ASSERT_TRUE(service->SetActive(true, &error));
    EXPECT_EQ(state->identities_destroyed, 0U);
  }
  EXPECT_TRUE(state->active);
  EXPECT_EQ(state->requests, (std::vector<bool>{true}));
  EXPECT_EQ(state->identities_destroyed, 1U);
}
TEST(VerifiedChrony, InactiveManagerCannotReleaseAnIdentityWhoseProcessRemainsAlive) {
  auto state = std::make_shared<State>(); std::string error;
  auto service = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  ASSERT_TRUE(service->SetActive(true, &error));
  state->orphan = true;
  EXPECT_FALSE(service->SetActive(false, &error));
  EXPECT_EQ(error, "inactive chrony service retains a live process");
  EXPECT_EQ(state->identities_destroyed, 0U);
  bool active = true;
  EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
  state->snapshot.unit.main_pid = 0;
  const auto requests = state->requests.size();
  EXPECT_FALSE(service->SetActive(true, &error)); EXPECT_EQ(state->requests.size(), requests);
  state->orphan = false;
  state->exit_readable = false;
  EXPECT_FALSE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_EQ(error, "process exit unavailable"); EXPECT_EQ(state->identities_destroyed, 0U);
  state->exit_readable = true;
  EXPECT_TRUE(service->Active(&active, &error)); EXPECT_FALSE(active);
  EXPECT_EQ(state->identities_destroyed, 1U);
}
TEST(VerifiedChrony, ReplacementDuringReadinessRefusesUntilExplicitStopAndFreshStart) {
  auto state = std::make_shared<State>(); std::string error;
  auto verified = CreateVerifiedChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state), &error);
  unsigned probes = 0;
  auto ready = CreateReadyTimeService(std::move(verified), {"127.0.0.1", 123, std::chrono::milliseconds(100)},
      [state, &probes](const auto&, auto, auto, auto* reply, auto*) {
        ++probes; state->snapshot.unit.main_pid = 43;
        *reply = {0, 8, true}; return true;
      }, &error);
  ASSERT_NE(ready, nullptr);
  EXPECT_FALSE(ready->SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_EQ(state->processes, 1U); EXPECT_EQ(state->identities_destroyed, 0U);
  EXPECT_FALSE(ready->SetActive(true, &error)); EXPECT_EQ(probes, 1U);
  EXPECT_TRUE(ready->SetActive(false, &error)); EXPECT_EQ(state->identities_destroyed, 1U);
  EXPECT_TRUE(ready->SetActive(true, &error)); EXPECT_EQ(state->processes, 2U);
  EXPECT_TRUE(ready->SetActive(false, &error));
}
TEST(VerifiedChrony, NativeReadyFactoryValidatesBeforeAdmissionOrProbe) {
  unsigned admissions = 0, probes = 0; std::string error;
  SystemdTimeAuthorityPolicy authority{.owned_unit=Policy().unit, .competing_units={"competing.service"},
      .authority_owner=std::make_shared<int>(1), .admit_host_clock=[&](std::string*) { ++admissions; return true; }};
  ReadyTimeService::Probe probe = [&](const auto&, auto, auto, auto*, auto*) { ++probes; return true; };
  TimeReadinessPolicy readiness{"127.0.0.1", 1123, std::chrono::milliseconds(100)};
  EXPECT_EQ(CreateNativeReadyChronyTimeService(Policy(), authority, readiness, {}, &error), nullptr);
  auto bad = readiness; bad.port = 0;
  EXPECT_EQ(CreateNativeReadyChronyTimeService(Policy(), authority, bad, probe, &error), nullptr);
  auto wrong = authority; wrong.owned_unit = "other.service";
  EXPECT_EQ(CreateNativeReadyChronyTimeService(Policy(), wrong, readiness, probe, &error), nullptr);
  auto service = CreateNativeReadyChronyTimeService(Policy(), authority, readiness, probe, &error);
#if defined(__linux__)
  EXPECT_NE(service, nullptr); // Construction must not query non-existent deployment paths/units.
#else
  EXPECT_EQ(service, nullptr);
#endif
  EXPECT_EQ(admissions, 0U); EXPECT_EQ(probes, 0U);
}
std::unique_ptr<TimeService> OwnedReady(std::shared_ptr<State> state,
    ReadyTimeService::Probe probe, std::string* error, std::chrono::milliseconds timeout = std::chrono::milliseconds(100)) {
  return CreateVerifiedReadyChronyTimeService(std::make_unique<Service>(state), Policy(), Checks(state),
      {"127.0.0.1", 123, timeout}, std::move(probe), error);
}
TEST(VerifiedChrony, OwnedBindingProbeConstructionIsPureAndSuccessReadsBeforeAndAfter) {
  auto state = std::make_shared<State>(); std::string error; unsigned probes = 0;
  auto ready = OwnedReady(state, [&](const auto&, auto, auto budget, auto* result, auto*) {
    ++probes; EXPECT_EQ(state->socket_reads, 1U);
    EXPECT_GT(budget.count(), 0); EXPECT_LE(budget.count(), 100);
    *result = {0, 8, true}; return true;
  }, &error);
  ASSERT_NE(ready, nullptr); EXPECT_EQ(state->processes, 0U); EXPECT_EQ(state->socket_reads, 0U);
  EXPECT_TRUE(ready->SetActive(true, &error)) << error;
  EXPECT_EQ(probes, 1U); EXPECT_EQ(state->socket_reads, 2U); EXPECT_EQ(state->processes, 1U);
  EXPECT_TRUE(ready->SetActive(false, &error)); EXPECT_EQ(state->identities_destroyed, 1U);
}
TEST(VerifiedChrony, MissingBindingTimesOutWithoutProtocolProbeOrImplicitStop) {
  auto state = std::make_shared<State>(); state->bindings.clear();
  std::string error; unsigned probes = 0;
  auto ready = OwnedReady(state, [&](const auto&, auto, auto, auto*, auto*) { ++probes; return true; },
      &error, std::chrono::milliseconds(3));
  EXPECT_FALSE(ready->SetActive(true, &error)); EXPECT_TRUE(state->active); EXPECT_EQ(probes, 0U);
  EXPECT_EQ(state->processes, 1U); EXPECT_GT(state->socket_reads, 0U);
  EXPECT_TRUE(ready->SetActive(false, &error));
}
TEST(VerifiedChrony, InspectionFailureNeverRetriesOrCallsProtocolProbe) {
  auto state = std::make_shared<State>(); state->sockets_readable = false;
  std::string error; unsigned probes = 0;
  auto ready = OwnedReady(state, [&](const auto&, auto, auto, auto*, auto*) { ++probes; return true; }, &error);
  EXPECT_FALSE(ready->SetActive(true, &error)); EXPECT_EQ(error, "socket inspection denied");
  EXPECT_EQ(probes, 0U); EXPECT_EQ(state->socket_reads, 1U); EXPECT_TRUE(state->active);
  EXPECT_TRUE(ready->SetActive(false, &error));
}
TEST(VerifiedChrony, UnsupportedSocketCapabilityCannotFallBackToProtocolOnlyReadiness) {
  auto state = std::make_shared<State>(); state->sockets_supported = false;
  std::string error; unsigned probes = 0;
  auto ready = OwnedReady(state, [&](const auto&, auto, auto, auto*, auto*) { ++probes; return true; }, &error);
  EXPECT_FALSE(ready->SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_EQ(error, "UDP inspection is unavailable for this process identity");
  EXPECT_EQ(probes, 0U); EXPECT_EQ(state->socket_reads, 1U);
  EXPECT_TRUE(ready->SetActive(false, &error));
}
TEST(VerifiedChrony, LostBindingAfterValidResponseRefusesUntilExplicitCompensation) {
  auto state = std::make_shared<State>(); std::string error;
  auto ready = OwnedReady(state, [state](const auto&, auto, auto, auto* reply, auto*) {
    *reply = {0, 8, true}; state->bindings.clear(); return true;
  }, &error);
  EXPECT_FALSE(ready->SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_EQ(error, "owned process lost readiness UDP binding");
  EXPECT_EQ(state->processes, 1U); EXPECT_EQ(state->identities_destroyed, 0U);
  EXPECT_TRUE(ready->SetActive(false, &error));
}
TEST(VerifiedChrony, MetadataChangeInsideSocketInspectionPreventsProtocolProbe) {
  auto state = std::make_shared<State>(); std::string error; unsigned probes = 0;
  state->during_socket_read = [state=state.get()] { state->snapshot.unit.main_pid = 43; };
  auto ready = OwnedReady(state, [&](const auto&, auto, auto, auto*, auto*) { ++probes; return true; }, &error);
  EXPECT_FALSE(ready->SetActive(true, &error)); EXPECT_TRUE(state->active); EXPECT_EQ(probes, 0U);
  EXPECT_EQ(state->processes, 1U); EXPECT_EQ(state->identities_destroyed, 0U);
  EXPECT_TRUE(ready->SetActive(false, &error));
}
TEST(VerifiedChrony, BindingAppearsDuringWaitWithoutRecaptureOrExtraProbe) {
  auto state = std::make_shared<State>(); state->bindings.clear();
  state->during_socket_read = [state=state.get()] { state->bindings = {{"127.0.0.1", 123}}; };
  std::string error; unsigned probes = 0;
  auto ready = OwnedReady(state, [&](const auto&, auto, auto, auto* reply, auto*) {
    ++probes; *reply = {0, 8, true}; return true;
  }, &error);
  EXPECT_TRUE(ready->SetActive(true, &error)) << error;
  EXPECT_EQ(probes, 1U); EXPECT_EQ(state->processes, 1U); EXPECT_GE(state->socket_reads, 3U);
  EXPECT_TRUE(ready->SetActive(false, &error));
}
TEST(VerifiedChrony, ProbeOverrunCannotAcknowledgeOtherwiseValidOwnership) {
  auto state = std::make_shared<State>(); std::string error;
  auto ready = OwnedReady(state, [](const auto&, auto, auto, auto* reply, auto*) {
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    *reply = {0, 8, true}; return true;
  }, &error, std::chrono::milliseconds(5));
  EXPECT_FALSE(ready->SetActive(true, &error)); EXPECT_TRUE(state->active);
  EXPECT_NE(error.find("budget"), std::string::npos);
  EXPECT_TRUE(ready->SetActive(false, &error));
}
}
}
