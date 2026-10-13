// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Test-only owner bootstrap for injected or retained live-test lifecycle.
 * Controls below are fixture diagnostics, not dangd contract extensions; this
 * translation unit is never linked into the ordinary development module.
 * Native callback input proves retention only: deployment trust and clock/
 * endpoint confinement are explicitly established by the separate live harness.
 */
#include <cstdlib>
#include <optional>
#include "plugins/ntp/src/freebsd/ntpd_context.h"
#include "plugins/ntp/src/freebsd/ntpd_owned.h"
#include "tests/ntp_native_owner_fixture.h"
namespace dang::ntp::test {
NtpNativeOwnerFixtureV1 native{};
std::shared_ptr<void> native_anchor;
std::string native_file, native_prefix;
bool bootstrapped = false;
std::optional<NtpdOwnedPolicy> owned_policy;
unsigned owned_probe_calls = 0;
bool refuse_probe = false;
class Service final : public TimeService {
 public:
  bool active = true, refuse_stop = false;
  unsigned calls = 0;
  bool Active(bool* value, std::string* error) override {
    if (!native.owner) { *value = active; return true; }
    ++calls; int observed = 0; const char* detail = nullptr;
    const bool ok = native.active(native.owner, &observed, &detail) != 0;
    *value = observed != 0;
    if (!ok && error) *error = detail ? detail : "native fixture activity failed";
    return ok;
  }
  bool SetActive(bool value, std::string* error) override {
    ++calls;
    if (!value && refuse_stop) { *error = "fixture stop refusal"; return false; }
    if (native.owner) {
      const char* detail = nullptr;
      const bool ok = native.set_active(native.owner, value ? 1 : 0, &detail) != 0;
      if (!ok && error) *error = detail ? detail : "native fixture transition failed";
      return ok;
    }
    active = value; return true;
  }
};
Service* service = nullptr;
std::weak_ptr<NtpdDeploymentContext> deployment;
std::shared_ptr<NtpdDeploymentContext> CreateOwner() {
  bootstrapped = true;
  if (owned_policy) {
    std::string error;
    auto owner = CreateOwnedNtpdContext(std::move(*owned_policy), &error);
    owned_policy.reset();
    deployment = owner; return owner; // Failure must never fall back to fake mode.
  }
  if (native_anchor) {
    auto lifecycle = std::make_unique<Service>(); service = lifecycle.get();
    auto owner = std::make_shared<NtpdDeploymentContext>(std::move(lifecycle),
        native_file, native_prefix, std::move(native_anchor));
    deployment = owner; return owner;
  }
  const char* file = std::getenv("DANG_NTP_OWNER_FIXTURE_FILE");
  if (!file || *file != '/') return nullptr;
  auto lifecycle = std::make_unique<Service>(); service = lifecycle.get();
  auto owner = std::make_shared<NtpdDeploymentContext>(std::move(lifecycle), file);
  deployment = owner; return owner;
}
}
/** Test-only explicit bootstrap; the module does not discover/adopt any daemon.
 * Copy strings and retain the validated harness owner before it can be dropped.
 */
extern "C" int dang_ntp_fixture_register_native(const NtpNativeOwnerFixtureV1* input) {
  using namespace dang::ntp::test;
  if (bootstrapped || native_anchor || owned_policy || !input || !input->configuration ||
      input->configuration[0] != '/' || !input->native_prefix || !input->owner ||
      !input->retain || !input->release || !input->active || !input->set_active) return 0;
  native_file = input->configuration; native_prefix = input->native_prefix;
  native = *input;
  native.retain(native.owner);
  native_anchor = std::shared_ptr<void>(native.owner, native.release);
  return 1;
}
/** Test-only native policy registration. Construction occurs in the initializer,
 * using the reusable native bootstrap; no host lifecycle is borrowed/adopted.
 */
extern "C" int dang_ntp_fixture_register_owned(const NtpOwnedBootstrapFixtureV1* input) {
  using namespace dang::ntp::test;
  if (bootstrapped || native_anchor || owned_policy || !input || !input->directory ||
      input->directory[0] != '/' || !input->native_prefix || input->clock_jail <= 0 ||
      !input->owner || !input->retain || !input->release || !input->probe) return 0;
  dang::ntp::NtpdOwnedPolicy policy;
  policy.directory = input->directory; policy.native_prefix = input->native_prefix;
  policy.clock_jail = input->clock_jail; policy.allow_temporary_ancestors = true;
  input->retain(input->owner);
  policy.confinement_owner = std::shared_ptr<void>(input->owner, input->release);
  // Capture only primitive callback/cookie values; the policy/context's strong
  // anchor retains storage. The callback never captures its containing owner.
  policy.probe = [cookie = input->owner, probe = input->probe](const std::string& address,
      std::uint16_t port, std::chrono::milliseconds timeout, dang::ntp::NtpReadiness* result, std::string* error) {
    ++owned_probe_calls;
    if (refuse_probe || address != "127.0.0.1" || port != 123) {
      *error = "fixture owned-probe refusal"; return false;
    }
    unsigned leap = 0, stratum = 0; int synchronized = 0; const char* detail = nullptr;
    if (!probe(cookie, static_cast<int>(timeout.count()), &leap, &stratum, &synchronized, &detail)) {
      *error = detail ? detail : "owned probe callback failed"; return false;
    }
    result->leap_indicator = leap; result->stratum = stratum;
    result->synchronized = synchronized != 0; return true;
  };
  owned_policy = std::move(policy); return 1;
}
/** Observe counters or inject a failure; never implicit native recovery. */
extern "C" unsigned dang_ntp_fixture_calls() {
  using namespace dang::ntp::test; return service ? service->calls : owned_probe_calls;
}
extern "C" void dang_ntp_fixture_refuse_stop(int value) {
  if (dang::ntp::test::service) dang::ntp::test::service->refuse_stop = value != 0;
}
extern "C" void dang_ntp_fixture_refuse_probe(int value) { dang::ntp::test::refuse_probe = value != 0; }
/** Lifecycle activity only; transitional context refuses observation. */
extern "C" int dang_ntp_fixture_activity() {
  auto owner = dang::ntp::test::deployment.lock(); bool active = false; std::string error;
  if (!owner || !owner->ObserveActive(&active, &error)) return -1;
  return active ? 1 : 0;
}
extern "C" int dang_ntp_fixture_pending() {
  auto owner = dang::ntp::test::deployment.lock(); return owner && owner->recovery_pending();
}
/** Explicit recovery/shutdown outside the outcome callback. */
extern "C" int dang_ntp_fixture_recover() {
  auto owner = dang::ntp::test::deployment.lock(); std::string error, path;
  return owner && owner->Recover(&error, &path);
}
extern "C" int dang_ntp_fixture_shutdown() {
  auto owner = dang::ntp::test::deployment.lock(); std::string error;
  return owner && owner->Shutdown(&error);
}
