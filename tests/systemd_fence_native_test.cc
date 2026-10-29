// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit root-only D-Bus mask test on a unique absent service.
 * By default no clock daemon or interface is configured. Optional --chronyd
 * /absolute/trusted/binary exercises a private clock-denied daemon: no package
 * installation, upstream sources, NTP listener, or normal clock service changes.
 * Unique masks and temporary definitions are removed; no shell is used.
 */
#include "plugins/common/systemd_unit.h"
#include "plugins/ntp/src/systemd_admission.h"
#include "plugins/ntp/src/unit_bound_time_service.h"
#include "plugins/ntp/src/verified_chrony_service.h"
#include "plugins/ntp/src/linux/chrony_process.h"
#include <systemd/sd-bus.h>
#include <fcntl.h>
#include <cerrno>
#include <unistd.h>
#include <iostream>
#include <filesystem>
#include <fstream>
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
  std::string owned = "dangd-clock-owned-test-" + std::to_string(getpid()) + ".service";
  std::string alias = "dangd-clock-owned-alias-test-" + std::to_string(getpid()) + ".service";
  bool runtime = false, persistent = false;
  bool definition = false, alias_link = false;
  std::string chrony_root;
  bool PrepareChronyFiles() {
    char pattern[] = "/tmp/dang-chrony-execution-test-XXXXXX";
    const auto* directory = mkdtemp(pattern);
    if (!directory) return false;
    chrony_root = directory;
    std::ofstream wrapper(chrony_root + "/main.conf");
    wrapper << "include " << chrony_root << "/managed.conf\ncmdport 0\n";
    wrapper.close();
    std::ofstream fragment(chrony_root + "/managed.conf"); fragment.close();
    return static_cast<bool>(wrapper) && static_cast<bool>(fragment);
  }
  bool InstallOwned(const std::string& live_binary = {}) {
    const std::string directory = "/run/systemd/system/";
    const int fd = open((directory + owned).c_str(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (fd < 0) return false;
    definition = true;
    const std::string text = live_binary.empty() ? "[Unit]\nDescription=Disposable canonical identity test\n[Service]\n"
        "Type=oneshot\nExecStart=/usr/bin/true\nRemainAfterExit=yes\n"
        "NoNewPrivileges=yes\nCapabilityBoundingSet=~CAP_SYS_TIME\n" :
        "[Unit]\nDescription=Disposable clock-denied chrony test\n[Service]\nType=exec\n"
        "ExecStart=" + live_binary + " -n -x -u root -f " + chrony_root + "/main.conf\n"
        "NoNewPrivileges=yes\nCapabilityBoundingSet=~CAP_SYS_TIME\n"
        "TimeoutStartSec=10\nTimeoutStopSec=10\n";
    std::size_t written = 0;
    while (written < text.size()) {
      const auto count = write(fd, text.data() + written, text.size() - written);
      if (count < 0 && errno == EINTR) continue;
      if (count <= 0) { close(fd); return false; }
      written += static_cast<std::size_t>(count);
    }
    if (close(fd) != 0 || symlink(owned.c_str(), (directory + alias).c_str()) != 0) return false;
    alias_link = true; return Reload();
  }
  bool CleanOwned() {
    if (definition) {
      std::string error;
      if (!dang::native::ChangeSystemdUnit(owned, dang::native::UnitOperation::kStop, &error)) {
        std::cerr << "owned test unit stop: " << error << '\n'; return false;
      }
    }
    if (alias_link) {
      if (unlink(("/run/systemd/system/" + alias).c_str()) != 0) return false;
      alias_link = false;
    }
    if (definition) {
      if (unlink(("/run/systemd/system/" + owned).c_str()) != 0) return false;
      definition = false;
    }
    return Reload();
  }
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
    bool stopped = true;
    if (definition || alias_link)
      if (!CleanOwned()) {
        stopped = false;
        std::cerr << "owned service cleanup remains required for " << owned << '\n';
      }
    if (runtime || persistent)
      if (!Clean()) std::cerr << "test mask cleanup remains required for " << unit << '\n';
    // Never delete a possibly live daemon's inputs on uncertain stop/cleanup.
    if (!chrony_root.empty() && stopped) {
      std::error_code error; std::filesystem::remove_all(chrony_root, error);
      if (error) std::cerr << "chrony scratch cleanup remains required for " << chrony_root << '\n';
    }
    if (!chrony_root.empty() && !stopped)
      std::cerr << "retained chrony scratch for explicit recovery: " << chrony_root << '\n';
    sd_bus_flush_close_unref(bus);
  }
};
}
int main(int argc, char** argv) {
  // Restrict the optional executable to unquoted, specifier-free unit syntax.
  // File ownership, ancestor trust and live identity are checked by the factory.
  std::string live_binary;
  if (argc == 3 && std::string(argv[1]) == "--chronyd") {
    live_binary = argv[2];
    if (live_binary.empty() || live_binary.front() != '/' || live_binary.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_.-") != std::string::npos) return 2;
  } else if (argc != 1) return 2;
  if (geteuid() != 0) return 2;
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
  if (!test.InstallOwned()) return 1;
  auto bound_policy = policy; bound_policy.owned_unit = test.owned;
  auto bound = dang::ntp::CreateUnitBoundSystemdAuthorityTimeService(bound_policy, &error);
  bool bound_active = true;
  if (!bound || !bound->Active(&bound_active, &error) || bound_active) return 1;
  if (!test.PrepareChronyFiles()) return 1;
  dang::ntp::ChronyExecutionPolicy execution{.unit=test.owned, .root=test.chrony_root,
      .binary="/usr/bin/true", .definition="/run/systemd/system/" + test.owned};
  auto verified = dang::ntp::CreateNativeVerifiedChronyTimeService(execution, bound_policy, &error);
  if (!verified || verified->SetActive(true, &error) ||
      error.find("execution/clock policy") == std::string::npos ||
      !bound->Active(&bound_active, &error) || bound_active) return 1;
  if (dang::ntp::ValidateChronyProcess(static_cast<std::uint32_t>(getpid()),
      "/usr/bin/true", {"wrong-argv"}, 0, &error)) return 1;
  std::cout << "PASS: verified chrony refuses non-chrony unit policy before start and unrelated process identity\n";
  if (!bound->SetActive(true, &error) || !bound->Active(&bound_active, &error) || !bound_active) {
    std::cerr << "unit-bound lifecycle: " << error << '\n'; return 1;
  }
  std::string canonical;
  if (dang::native::SystemdCanonicalService(test.owned, nullptr, &error)) return 1;
  canonical = "stale";
  if (dang::native::SystemdCanonicalService("../bad.service", &canonical, &error) || !canonical.empty()) return 1;
  if (!dang::native::SystemdCanonicalService(test.alias, &canonical, &error) || canonical != test.owned) return 1;
  bound_policy.owned_unit = test.alias;
  auto redirected = dang::ntp::CreateUnitBoundSystemdAuthorityTimeService(bound_policy, &error);
  bool alias_active = true;
  if (!redirected || redirected->Active(&alias_active, &error) || alias_active ||
      redirected->SetActive(false, &error) || !bound->Active(&bound_active, &error) || !bound_active) return 1;
  observed->admitted = false;
  if (!bound->SetActive(false, &error) || !bound->Active(&bound_active, &error) || bound_active) return 1;
  observed->admitted = true;
  if (!test.CleanOwned()) return 1;
  std::cout << "PASS: canonical native lifecycle starts/stops harmless oneshot; alias cannot observe or stop it\n";
  if (!live_binary.empty()) {
    // All daemon-owned paths are unique to this invocation; port 0 disables NTP
    // service, cmdport 0 disables UDP control, and the Unix socket stays private.
    std::ofstream wrapper(test.chrony_root + "/main.conf");
    wrapper << "include " << test.chrony_root << "/managed.conf\ncmdport 0\npidfile "
            << test.chrony_root << "/chronyd.pid\nbindcmdaddress " << test.chrony_root << "/chronyd.sock\n";
    wrapper.close();
    std::ofstream fragment(test.chrony_root + "/managed.conf");
    fragment << "port 0\nlocal stratum 8\n"; fragment.close();
    execution.binary = live_binary;
    execution.type = dang::ntp::ChronyUnitType::kExec;
    if (!wrapper || !fragment || !dang::ntp::ValidateChronyExecutionPolicy(execution, &error) ||
        !test.InstallOwned(live_binary)) return 1;
    bound_policy.owned_unit = test.owned;
    auto live = dang::ntp::CreateNativeVerifiedChronyTimeService(execution, bound_policy, &error);
    bool live_active = true;
    if (!live || !live->Active(&live_active, &error) || live_active ||
        !live->SetActive(true, &error) || !live->Active(&live_active, &error) || !live_active) {
      std::cerr << "clock-denied chrony lifecycle: " << error << '\n'; return 1;
    }
    // Execution tampering must not prevent explicit stop: Active refuses the
    // invalid wrapper, while stop uses the still-canonical owned unit directly.
    std::ofstream invalid(test.chrony_root + "/main.conf", std::ios::app);
    invalid << "invalid-fixture-directive\n"; invalid.close();
    if (!invalid || live->Active(&live_active, &error) || live_active ||
        !live->SetActive(false, &error) || !bound->Active(&live_active, &error) ||
        live_active || !test.CleanOwned()) return 1;
    std::cout << "PASS: private real chronyd starts with -x and no CAP_SYS_TIME; live identity verified; invalid wrapper refuses observation but permits explicit stop\n";
  }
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
