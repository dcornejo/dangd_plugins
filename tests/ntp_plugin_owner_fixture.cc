// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Test-only owner bootstrap for injected or retained live-test lifecycle.
 * Controls below are fixture diagnostics, not dangd contract extensions; this
 * translation unit is never linked into the ordinary development module.
 * Native callback input proves retention only: deployment trust and clock/
 * endpoint confinement are explicitly established by the separate live harness.
 */
#include <cstdlib>
#include "plugins/ntp/src/freebsd/ntpd_context.h"
#include "tests/ntp_native_owner_fixture.h"
namespace dang::ntp::test {
NtpNativeOwnerFixtureV1 native{};
std::shared_ptr<void> native_anchor;
std::string native_file, native_prefix;
bool bootstrapped = false;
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
  if (bootstrapped || native_anchor || !input || !input->configuration ||
      input->configuration[0] != '/' || !input->native_prefix || !input->owner ||
      !input->retain || !input->release || !input->active || !input->set_active) return 0;
  native_file = input->configuration; native_prefix = input->native_prefix;
  native = *input;
  native.retain(native.owner);
  native_anchor = std::shared_ptr<void>(native.owner, native.release);
  return 1;
}
/** Observe counters or inject a failure; never implicit native recovery. */
extern "C" unsigned dang_ntp_fixture_calls() { return dang::ntp::test::service->calls; }
extern "C" void dang_ntp_fixture_refuse_stop(int value) { dang::ntp::test::service->refuse_stop = value != 0; }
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
