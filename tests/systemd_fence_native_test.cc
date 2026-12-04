// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit root-only D-Bus mask test on a unique absent service.
 * By default no clock daemon or interface is configured. Optional --chronyd
 * /absolute/trusted/binary exercises a private clock-denied daemon: no package
 * installation, upstream sources, NTP listener, or normal clock service changes.
 * --chronyd-readiness instead probes only loopback in a private service network
 * namespace. The probe worker enters that namespace; the main thread never does.
 * Unique masks and temporary definitions are removed; no shell is used.
 */
#include "plugins/common/systemd_unit.h"
#include "plugins/ntp/src/systemd_admission.h"
#include "plugins/ntp/src/unit_bound_time_service.h"
#include "plugins/ntp/src/verified_chrony_service.h"
#include "plugins/ntp/src/linux/chrony_process.h"
#include "plugins/ntp/src/ready_time_service.h"
#include <systemd/sd-bus.h>
#include <sched.h>
#include <sys/stat.h>
#include <net/if.h>
#include <fcntl.h>
#include <cerrno>
#include <unistd.h>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <thread>
namespace {
constexpr const char* service = "org.freedesktop.systemd1";
constexpr const char* path = "/org/freedesktop/systemd1";
constexpr const char* manager = "org.freedesktop.systemd1.Manager";
/** Test-only namespace confinement, not a production UDP owner attestation.
 * Read MainPID before/after the joined worker, require a namespace distinct from
 * the test thread, and never change the main thread's namespace. Bounded probe
 * retries accommodate asynchronous socket binding after Type=exec completion.
 * Caller separately brackets this operation with verified lifecycle snapshots.
 */
bool ProbePrivateNetwork(const std::string& unit, const std::string& address,
    std::uint16_t port, std::chrono::milliseconds timeout,
    dang::ntp::NtpReadiness* result, std::string* error) {
  if (result) *result = {};
  dang::native::UnitPolicy before, after;
  if (!dang::native::SystemdUnitPolicy(unit, &before, error)) return false;
  if (!before.main_pid) {
    if (error) *error = "test daemon lacks a live main process";
    return false;
  }
  const int target = open(("/proc/" + std::to_string(before.main_pid) + "/ns/net").c_str(), O_RDONLY | O_CLOEXEC);
  const int current = open("/proc/thread-self/ns/net", O_RDONLY | O_CLOEXEC);
  struct stat a{}, b{};
  const bool distinct = target >= 0 && current >= 0 && fstat(target, &a) == 0 &&
      fstat(current, &b) == 0 && (a.st_dev != b.st_dev || a.st_ino != b.st_ino);
  if (current >= 0) close(current);
  if (!distinct) {
    if (target >= 0) close(target);
    if (error) *error = "test daemon lacks a distinct private network namespace";
    return false;
  }
  bool ready = false;
  std::thread worker([&] {
    if (setns(target, CLONE_NEWNET) != 0) {
      if (error) *error = "cannot enter test daemon network namespace";
      return;
    }
    // Refuse probing if this is not the sterile loopback-only test namespace.
    auto* interfaces = if_nameindex();
    const bool loopback_only = interfaces && interfaces[0].if_index != 0 &&
        std::string(interfaces[0].if_name) == "lo" && interfaces[1].if_index == 0;
    if (interfaces) if_freenameindex(interfaces);
    if (!loopback_only) {
      if (error) *error = "test network namespace is not loopback-only";
      return;
    }
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
      const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
          deadline - std::chrono::steady_clock::now());
      if (remaining.count() <= 0) break;
      if (dang::ntp::ProbeLocalNtp(address, port,
          std::min(remaining, std::chrono::milliseconds(100)), result, error)) {
        ready = true; break;
      }
      std::this_thread::sleep_for(std::min(remaining, std::chrono::milliseconds(10)));
    }
  });
  worker.join(); close(target);
  if (!dang::native::SystemdUnitPolicy(unit, &after, error)) {
    if (result) *result = {};
    return false;
  }
  if (before.main_pid != after.main_pid) {
    if (result) *result = {};
    if (error) *error = "test daemon MainPID changed during private probe";
    return false;
  }
  const int observed = open(("/proc/" + std::to_string(after.main_pid) + "/ns/net").c_str(), O_RDONLY | O_CLOEXEC);
  struct stat c{}, d{};
  const bool stable = observed >= 0 && fstat(observed, &c) == 0 &&
      c.st_dev == a.st_dev && c.st_ino == a.st_ino &&
      stat("/proc/thread-self/ns/net", &d) == 0 && d.st_dev == b.st_dev && d.st_ino == b.st_ino;
  if (observed >= 0) close(observed);
  if (!stable) {
    if (result) *result = {};
    if (error) *error = "test daemon or main thread network namespace changed";
    return false;
  }
  return ready;
}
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
  bool InstallOwned(const std::string& live_binary = {}, bool private_network = false) {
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
        "TimeoutStartSec=10\nTimeoutStopSec=10\n" +
        (private_network ? "PrivateNetwork=yes\n" : "");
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
  const bool readiness = argc == 3 && std::string(argv[1]) == "--chronyd-readiness";
  if (argc == 3 && (std::string(argv[1]) == "--chronyd" || readiness)) {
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
      "/usr/bin/true", {"wrong-argv"}, {0, 0, {}}, "/system.slice/unrelated.service", &error)) return 1;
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
    // All daemon-owned paths are unique. Default live mode disables NTP; the
    // readiness variant serves only a private network namespace's loopback.
    // Both disable UDP control and keep the Unix socket in private scratch.
    std::ofstream wrapper(test.chrony_root + "/main.conf");
    wrapper << "include " << test.chrony_root << "/managed.conf\ncmdport 0\npidfile "
            << test.chrony_root << "/chronyd.pid\nbindcmdaddress " << test.chrony_root << "/chronyd.sock\n";
    if (readiness) wrapper << "bindaddress 127.0.0.1\nallow 127.0.0.1\n";
    wrapper.close();
    std::ofstream fragment(test.chrony_root + "/managed.conf");
    fragment << (readiness ? "port 123\n" : "port 0\n") << "local stratum 8\n"; fragment.close();
    execution.binary = live_binary;
    execution.type = dang::ntp::ChronyUnitType::kExec;
    if (!wrapper || !fragment || !dang::ntp::ValidateChronyExecutionPolicy(execution, &error) ||
        !test.InstallOwned(live_binary, readiness)) return 1;
    bound_policy.owned_unit = test.owned;
    auto live = dang::ntp::CreateNativeVerifiedChronyTimeService(execution, bound_policy, &error);
    bool live_active = true;
    if (!live || !live->Active(&live_active, &error) || live_active ||
        !live->SetActive(true, &error) || !live->Active(&live_active, &error) || !live_active) {
      std::cerr << "clock-denied chrony lifecycle: " << error << '\n';
      // Test-only failure detail, restricted to numeric kernel credential records.
      // Never dump argv, environment or the complete status snapshot.
      dang::native::UnitPolicy failed;
      if (dang::native::SystemdUnitPolicy(test.owned, &failed, nullptr) && failed.main_pid) {
        std::ifstream status("/proc/" + std::to_string(failed.main_pid) + "/status");
        std::string line;
        while (std::getline(status, line))
          if (line.starts_with("Uid:") || line.starts_with("Gid:") || line.starts_with("Groups:"))
            std::cerr << line << '\n';
      }
      return 1;
    }
    dang::native::UnitPolicy credentials;
    if (!dang::native::SystemdUnitPolicy(test.owned, &credentials, &error)) return 1;
    const auto arguments = dang::ntp::ChronyExecutionArguments(execution);
    auto retained = dang::ntp::PinChronyProcess(credentials.main_pid, live_binary, arguments,
        {0, 0, {}}, credentials.control_group, &error);
    if (!retained || !retained->Verify(credentials.main_pid, credentials.control_group, &error)) return 1;
    bool retained_exited = true;
    if (!retained->Exited(&retained_exited, &error) || retained_exited ||
        retained->Exited(nullptr, &error)) return 1;
    if (!dang::ntp::ValidateChronyProcess(credentials.main_pid, live_binary, arguments, {0, 0, {}}, credentials.control_group, &error) ||
        dang::ntp::ValidateChronyProcess(credentials.main_pid, live_binary, arguments, {1, 0, {}}, credentials.control_group, &error) ||
        dang::ntp::ValidateChronyProcess(credentials.main_pid, live_binary, arguments, {0, 1, {}}, credentials.control_group, &error) ||
        dang::ntp::ValidateChronyProcess(credentials.main_pid, live_binary, arguments, {0, 0, {0}}, credentials.control_group, &error) ||
        dang::ntp::ValidateChronyProcess(credentials.main_pid, live_binary, arguments, {0, 0, {0, 1}}, credentials.control_group, &error)) return 1;
    std::cout << "PASS: real chronyd UID/GID and empty supplementary set attested; wrong UID/GID and nonempty group policies refuse\n";
    for (const auto& cgroup : {std::string{}, std::string("/"), credentials.control_group + "/child",
                              std::string("/system.slice/unrelated.service")})
      if (dang::ntp::ValidateChronyProcess(credentials.main_pid, live_binary, arguments,
          {0, 0, {}}, cgroup, &error)) return 1;
    if (!live->Active(&live_active, &error) || !live_active) return 1;
    std::cout << "PASS: real chronyd belongs to exact manager cgroup; empty/root/descendant/unrelated policies refuse without moving or stopping it\n";
    if (!readiness) {
      dang::ntp::NtpReadiness refused{0, 8, true};
      if (ProbePrivateNetwork(test.owned, "127.0.0.1", 123, std::chrono::milliseconds(100),
          &refused, &error) || refused.stratum != 0 || refused.synchronized ||
          error.find("distinct private network namespace") == std::string::npos) return 1;
      std::cout << "PASS: private probe refuses shared host network namespace before UDP I/O\n";
    }
    std::unique_ptr<dang::ntp::TimeService> ready;
    if (readiness) {
      bool revoke_mask = false, replace_process = false;
      unsigned probes = 0;
      auto probe = [&](const std::string& address, std::uint16_t port,
          std::chrono::milliseconds timeout, dang::ntp::NtpReadiness* state, std::string* message) {
        ++probes;
        if (!ProbePrivateNetwork(test.owned, address, port, timeout, state, message)) return false;
        // Revoke only the disposable competitor mask after a valid reply. The
        // new outer guard must reject acknowledgement after the whole probe.
        if (revoke_mask) {
          if (!test.Mask(false, false)) return false;
          test.persistent = false;
          if (!test.Reload()) return false;
        }
        if (replace_process) {
          dang::native::UnitPolicy before, after;
          if (!dang::native::SystemdUnitPolicy(test.owned, &before, message) ||
              !bound->SetActive(false, message) || !bound->SetActive(true, message) ||
              !dang::native::SystemdUnitPolicy(test.owned, &after, message) ||
              !after.main_pid || before.main_pid == after.main_pid) return false;
        }
        return true;
      };
      // A wrong port must exhaust only the owned-binding wait, without sending
      // a protocol probe. Failure leaves the daemon for explicit compensation.
      auto unready = dang::ntp::CreateNativeReadyChronyTimeService(execution, bound_policy,
          {"127.0.0.1", 124, std::chrono::milliseconds(150)}, probe, &error);
      if (!unready || unready->SetActive(true, &error) || probes != 0 ||
          error != "owned readiness binding wait exceeded budget" || !live->Active(&live_active, &error) ||
          !live_active || !unready->SetActive(false, &error) ||
          !live->Active(&live_active, &error) || live_active) return 1;
      ready = dang::ntp::CreateNativeReadyChronyTimeService(execution, bound_policy,
          {"127.0.0.1", 123, std::chrono::milliseconds(3000)}, probe, &error);
      if (!ready || !ready->SetActive(true, &error)) {
        std::cerr << "private NTP readiness: " << error << '\n'; return 1;
      }
      dang::ntp::NtpReadiness reply;
      if (!probe("127.0.0.1", 123, std::chrono::milliseconds(1000), &reply, &error) ||
          reply.stratum != 8 || !live->Active(&live_active, &error) || !live_active) return 1;
      std::cout << "PASS: retained daemon owns UDP binding around private-network stratum-8 readiness; wrong port never calls protocol probe; explicit stop/restart succeeds\n";
      revoke_mask = true;
      if (ready->SetActive(true, &error) || error.find("competing service " + test.unit) == std::string::npos ||
          !live->Active(&live_active, &error) || !live_active) return 1;
      const auto completed_probes = probes;
      if (ready->SetActive(true, &error) || probes != completed_probes ||
          !ready->SetActive(false, &error) || !live->Active(&live_active, &error) || live_active) return 1;
      test.persistent = true;
      if (!test.Mask(true, false) || !test.Reload()) return 1;
      revoke_mask = false;
      if (!ready->SetActive(true, &error)) return 1;
      std::cout << "PASS: mask loss after valid readiness reply refuses activation acknowledgement; further start never probes; explicit stop and re-admitted restart succeed\n";
      replace_process = true;
      if (ready->SetActive(true, &error) || error.find("retained chrony process metadata changed") == std::string::npos ||
          !bound->Active(&live_active, &error) || !live_active) return 1;
      const auto replacement_probes = probes;
      if (ready->SetActive(true, &error) || probes != replacement_probes ||
          !ready->SetActive(false, &error)) return 1;
      replace_process = false;
      if (!ready->SetActive(true, &error)) return 1;
      std::cout << "PASS: daemon replacement after valid reply refuses acknowledgement and further start/probe; explicit stop and fresh identity restart succeed\n";
      // The retained probe's referenced test state must outlive the composite.
      // Stop after wrapper revocation here, before these captures leave scope.
      std::ofstream invalid(test.chrony_root + "/main.conf", std::ios::app);
      invalid << "invalid-fixture-directive\n"; invalid.close();
      if (!invalid || ready->Active(&live_active, &error) || live_active ||
          !ready->SetActive(false, &error) || !ready->Active(&live_active, &error) || live_active) return 1;
      ready.reset();
      std::cout << "PASS: owned readiness confirms inactive cleanup after wrapper authority is revoked\n";
    }
    // Execution tampering must not prevent explicit stop: Active refuses the
    // invalid wrapper, while stop uses the still-canonical owned unit directly.
    if (!readiness) {
      std::ofstream invalid(test.chrony_root + "/main.conf", std::ios::app);
      invalid << "invalid-fixture-directive\n"; invalid.close();
      if (!invalid || live->Active(&live_active, &error) || live_active) return 1;
    }
    if (!live->SetActive(false, &error) || !bound->Active(&live_active, &error) ||
        live_active || !test.CleanOwned()) return 1;
    if (retained->Verify(credentials.main_pid, credentials.control_group, &error) ||
        !retained->Exited(&retained_exited, &error) || !retained_exited) return 1;
    std::cout << "PASS: original retained pidfd refuses after acknowledged process exit without reopening by PID\n";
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
