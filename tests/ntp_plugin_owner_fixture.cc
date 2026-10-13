// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Test-only owner bootstrap. Real files, injected lifecycle, no daemon.
 * Controls below are fixture diagnostics, not dangd contract extensions; this
 * translation unit is never linked into the ordinary development module.
 */
#include <cstdlib>
#include "plugins/ntp/src/freebsd/ntpd_context.h"
namespace dang::ntp::test {
class Service final : public TimeService {
 public:
  bool active = true, refuse_stop = false;
  unsigned calls = 0;
  bool Active(bool* value, std::string*) override { *value = active; return true; }
  bool SetActive(bool value, std::string* error) override {
    ++calls;
    if (!value && refuse_stop) { *error = "fixture stop refusal"; return false; }
    active = value; return true;
  }
};
Service* service = nullptr;
std::weak_ptr<NtpdDeploymentContext> deployment;
std::shared_ptr<NtpdDeploymentContext> CreateOwner() {
  const char* file = std::getenv("DANG_NTP_OWNER_FIXTURE_FILE");
  if (!file || *file != '/') return nullptr;
  auto lifecycle = std::make_unique<Service>(); service = lifecycle.get();
  auto owner = std::make_shared<NtpdDeploymentContext>(std::move(lifecycle), file);
  deployment = owner; return owner;
}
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
