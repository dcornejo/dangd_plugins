// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit root-only D-Bus mask test on a unique absent service.
 * No daemon, clock or interface is configured. Only this test's /dev/null mask
 * links may be created/removed, using the native manager API and no shell.
 */
#include "plugins/common/systemd_unit.h"
#include "plugins/ntp/src/systemd_admission.h"
#include <systemd/sd-bus.h>
#include <unistd.h>
#include <iostream>
namespace {
constexpr const char* service = "org.freedesktop.systemd1";
constexpr const char* path = "/org/freedesktop/systemd1";
constexpr const char* manager = "org.freedesktop.systemd1.Manager";
struct Observed {
  bool active = false, admitted = true;
  unsigned starts = 0, stops = 0, admissions = 0;
  std::function<bool()> during_start;
};
/** Only in-memory activity, never a clock daemon or systemd service start. */
class TestTimeService final : public dang::ntp::TimeService {
 public:
  explicit TestTimeService(std::shared_ptr<Observed> state) : state_(std::move(state)) {}
  bool Active(bool* active, std::string*) override { *active = state_->active; return true; }
  bool SetActive(bool active, std::string*) override {
    state_->active = active;
    if (!active) { ++state_->stops; return true; }
    ++state_->starts;
    return !state_->during_start || state_->during_start();
  }
 private:
  std::shared_ptr<Observed> state_;
};
struct Fixture {
  sd_bus* bus = nullptr;
  std::string unit = "dangd-clock-fence-native-test-" + std::to_string(getpid()) + ".service";
  bool runtime = false, persistent = false;
  bool Mask(bool create, bool temporary) {
    sd_bus_error error = SD_BUS_ERROR_NULL;
    const int result = create
        ? sd_bus_call_method(bus, service, path, manager, "MaskUnitFiles", &error,
            nullptr, "asbb", 1, unit.c_str(), temporary ? 1 : 0, 0)
        : sd_bus_call_method(bus, service, path, manager, "UnmaskUnitFiles", &error,
            nullptr, "asb", 1, unit.c_str(), temporary ? 1 : 0);
    if (result < 0) std::cerr << "test mask operation: " << (error.message ? error.message : "bus failure") << '\n';
    sd_bus_error_free(&error);
    return result >= 0;
  }
  bool Reload() {
    return sd_bus_call_method(bus, service, path, manager, "Reload", nullptr, nullptr, nullptr) >= 0;
  }
  bool Absent() {
    sd_bus_error error = SD_BUS_ERROR_NULL; sd_bus_message* reply = nullptr;
    const int result = sd_bus_call_method(bus, service, path, manager, "GetUnitFileState",
        &error, &reply, "s", unit.c_str());
    const bool absent = result < 0 && (sd_bus_error_has_name(&error,
        "org.freedesktop.systemd1.NoSuchUnitFile") || sd_bus_error_has_name(&error,
        "org.freedesktop.DBus.Error.FileNotFound"));
    if (!absent) std::cerr << "test absence query: " << (error.name ? error.name : "unit exists")
                          << ": " << (error.message ? error.message : "") << '\n';
    sd_bus_message_unref(reply); sd_bus_error_free(&error); return absent;
  }
  bool Clean() {
    bool ok = true;
    if (runtime) { if (Mask(false, true)) runtime = false; else ok = false; }
    if (persistent) { if (Mask(false, false)) persistent = false; else ok = false; }
    return Reload() && ok;
  }
  ~Fixture() {
    if (runtime || persistent)
      if (!Clean()) std::cerr << "test mask cleanup remains required for " << unit << '\n';
    sd_bus_flush_close_unref(bus);
  }
};
}
int main(int argc, char**) {
  if (argc != 1 || geteuid() != 0) return 2;
  Fixture test;
  if (sd_bus_open_system(&test.bus) < 0 ||
      sd_bus_set_method_call_timeout(test.bus, 5000000) < 0 || !test.Absent()) {
    std::cerr << "requires working native manager and an absent unique test unit\n"; return 1;
  }
  std::string error;
  auto observed = std::make_shared<Observed>();
  dang::ntp::SystemdTimeAuthorityPolicy policy;
  policy.owned_unit = "dangd-clock-owned-test-" + std::to_string(getpid()) + ".service";
  policy.competing_units = {test.unit}; policy.authority_owner = observed;
  policy.admit_host_clock = [observed](std::string*) { ++observed->admissions; return observed->admitted; };
  auto guarded = dang::ntp::CreateSystemdAuthorityTimeService(std::make_unique<TestTimeService>(observed),
      policy, &error);
  if (!guarded || observed->admissions != 0 || observed->starts != 0) return 1;
  if (guarded->SetActive(true, &error) || observed->starts != 0) return 1;
  if (dang::native::SystemdUnitStartInhibited(test.unit, std::chrono::milliseconds(0), &error) ||
      dang::native::SystemdUnitStartInhibited(test.unit, std::chrono::milliseconds(30001), &error)) return 1;
  if (dang::native::SystemdUnitStartInhibited(test.unit, &error)) return 1;
  test.runtime = true; // Retain cleanup obligation even on uncertain method failure.
  if (!test.Mask(true, true) || !test.Reload() ||
      dang::native::SystemdUnitStartInhibited(test.unit, &error)) return 1;
  std::cout << "PASS: missing service and runtime-only mask refuse persistent admission\n";
  if (!test.Mask(false, true)) return 1;
  test.runtime = false; test.persistent = true;
  if (!test.Mask(true, false) || !test.Reload() ||
      !dang::native::SystemdUnitStartInhibited(test.unit, &error)) {
    std::cerr << error << '\n'; return 1;
  }
  if (!guarded->SetActive(true, &error) || !observed->active || observed->starts != 1) {
    std::cerr << error << '\n'; return 1;
  }
  sd_bus_error refusal = SD_BUS_ERROR_NULL;
  const int started = sd_bus_call_method(test.bus, service, path, manager, "StartUnit",
      &refusal, nullptr, "ss", test.unit.c_str(), "replace");
  const bool masked = started < 0 && sd_bus_error_has_name(&refusal,
      "org.freedesktop.systemd1.UnitMasked");
  sd_bus_error_free(&refusal);
  if (!masked) return 1;
  std::cout << "PASS: persistent inactive mask admitted; native StartUnit refused as UnitMasked\n";
  // Revoke only the test competitor's mask inside delegated activation. The
  // production post-check must refuse acknowledgement, not silently stop/retry.
  observed->during_start = [&]() {
    if (!test.Mask(false, false)) return false;
    test.persistent = false; return test.Reload();
  };
  if (guarded->SetActive(true, &error) || !observed->active || observed->starts != 2 || observed->stops != 0)
    return 1;
  observed->during_start = {};
  if (guarded->SetActive(true, &error) || observed->starts != 2) return 1;
  observed->admitted = false;
  const auto admissions = observed->admissions;
  bool active = false;
  if (!guarded->Active(&active, &error) || !active || !guarded->SetActive(false, &error) ||
      observed->active || observed->stops != 1 || observed->admissions != admissions) return 1;
  std::cout << "PASS: native NTP admission blocks missing masks, rechecks after activation and preserves explicit cleanup\n";
  if (!test.Clean() || dang::native::SystemdUnitStartInhibited(test.unit, &error) || !test.Absent()) return 1;
  std::cout << "PASS: explicit unmask revokes admission; unique test mask removed\n";
  return 0;
}
