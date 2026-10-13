// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit FreeBSD live ntpd transaction in a clock-denied private VNET.
 * No physical/management interface is moved or configured. Only the test jail's
 * lo0 receives an address. The jail shares filesystem root solely to use base
 * ntpd and its libraries; all daemon files live in one root-owned scratch tree.
 * This is endpoint/clock isolation evidence, not a complete filesystem sandbox,
 * production ABI integration, synchronization, config readback or crash recovery.
 */
#include <sys/param.h>
#include <sys/jail.h>
#include <sys/uio.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/stat.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/in_var.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <fcntl.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstring>
#include <thread>
#include <dlfcn.h>
#include "plugins/common/process_descriptor.h"
#include "plugins/common/process_release.h"
#include "plugins/common/udp_owner.h"
#include "plugins/ntp/src/process_time_service.h"
#include "plugins/ntp/src/ready_time_service.h"
#include "plugins/ntp/src/freebsd/ntpd_deployment.h"
#include "plugins/ntp/src/freebsd/ntpd_transaction.h"
#include "plugins/ntp/src/freebsd/ntpd_config.h"
#include "plugins/ntp/src/freebsd/ntpd_action_adapter.h"
#include "plugins/ntp/src/freebsd/ntpd_context.h"
#include "plugins/ntp/src/freebsd/ntpd_owned.h"
#include "plugins/ntp/src/ntp_outcome.h"
#include "tests/ntp_native_owner_fixture.h"
#include "plugins/common/clock_agents.h"

namespace {
using namespace std::chrono_literals;
/** Test-owned deployment survives each prepared action adapter. Never transfer
 * live process authority into a per-transaction object that will be released. */
class BorrowedService final : public dang::ntp::TimeService {
 public:
  explicit BorrowedService(dang::ntp::TimeService& service) : service_(service) {}
  bool Active(bool* active, std::string* error) override { return service_.Active(active, error); }
  bool SetActive(bool active, std::string* error) override { return service_.SetActive(active, error); }
 private:
  dang::ntp::TimeService& service_;
};
bool Jailed() {
  int jailed = 0; std::size_t length = sizeof(jailed);
  return sysctlbyname("security.jail.jailed", &jailed, &length, nullptr, 0) == 0 && jailed == 1;
}
bool Publish(const std::string& marker, const std::string& value) {
  // Publish a complete observation atomically. A mere open() creates a visible
  // marker before buffered output finishes, racing the parent's stop request.
  const auto temporary = marker + ".tmp";
  {
    std::ofstream output(temporary);
    output << value;
    output.close();
    if (!output) return false;
  }
  std::error_code error;
  std::filesystem::rename(temporary, marker, error);
  return !error;
}
bool Loopback() {
  // A new VNET must contain only lo0. Refuse any unexpected network interface
  // before mutation; never configure an interface of a shared/management stack.
  ifaddrs* interfaces = nullptr;
  if (getifaddrs(&interfaces) < 0) return false;
  bool isolated = true;
  for (auto* item = interfaces; item; item = item->ifa_next)
    if (std::strcmp(item->ifa_name, "lo0") != 0) isolated = false;
  freeifaddrs(interfaces);
  if (!isolated) return false;
  const int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return false;
  ifreq flags{}; std::strcpy(flags.ifr_name, "lo0");
  bool success = ioctl(fd, SIOCGIFFLAGS, &flags) == 0;
  flags.ifr_flags = static_cast<short>(flags.ifr_flags | IFF_UP);
  success = success && ioctl(fd, SIOCSIFFLAGS, &flags) == 0;
  in_aliasreq address{}; std::strcpy(address.ifra_name, "lo0");
  address.ifra_addr.sin_len = sizeof(sockaddr_in);
  address.ifra_addr.sin_family = AF_INET;
  address.ifra_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.ifra_mask.sin_len = sizeof(sockaddr_in);
  address.ifra_mask.sin_family = AF_INET;
  address.ifra_mask.sin_addr.s_addr = htonl(0xff000000U);
  success = success && ioctl(fd, SIOCAIFADDR, &address) == 0;
  close(fd); return success;
}
int Helper(const std::string& mode, const std::string& marker) {
  if (!Jailed()) return 2;
  if (mode == "--loopback") {
    if (!Loopback()) return 1;
    if (!Publish(marker, "loopback-only")) return 1;
  } else if (mode == "--probe") {
    dang::ntp::NtpReadiness response;
    std::string error;
    const auto deadline = std::chrono::steady_clock::now() + 6s;
    bool ready = false;
    do {
      ready = dang::ntp::ProbeLocalNtp("127.0.0.1", 123, 250ms, &response, &error);
      if (!ready) std::this_thread::sleep_for(50ms);
    } while (!ready && std::chrono::steady_clock::now() < deadline);
    if (!ready) { std::ofstream(marker + ".error") << error; return 1; }
    if (!Publish(marker, std::to_string(response.leap_indicator) + " " +
        std::to_string(response.stratum) + " " + (response.synchronized ? "1" : "0"))) return 1;
  } else return 2;
  // Retain the exact helper until the parent acknowledges its marker, then
  // explicitly stop/reap it. Fast helper exit is not an exec/readiness handshake.
  for (;;) pause();
}
int Create(const std::string& name) {
  char n[] = "name", path[] = "path", slash[] = "/", persist[] = "persist";
  char vnet[] = "vnet", a[] = "allow.noadjtime", s[] = "allow.nosettime";
  int private_stack = JAIL_SYS_NEW;
  iovec parameters[] = {{n,sizeof(n)}, {const_cast<char*>(name.c_str()),name.size()+1},
    {path,sizeof(path)}, {slash,sizeof(slash)}, {persist,sizeof(persist)}, {nullptr,0},
    {vnet,sizeof(vnet)}, {&private_stack,sizeof(private_stack)},
    {a,sizeof(a)}, {nullptr,0}, {s,sizeof(s)}, {nullptr,0}};
  const int jid = jail_set(parameters, 12, JAIL_CREATE);
  if (jid <= 0) return -1;
  char key[] = "jid"; int queried = jid, observed = -1;
  iovec check[] = {{key,sizeof(key)}, {&queried,sizeof(queried)},
                   {vnet,sizeof(vnet)}, {&observed,sizeof(observed)}};
  if (jail_get(check, 4, 0) < 0 || observed != JAIL_SYS_NEW) {
    jail_remove(jid); return -1;
  }
  return jid;
}
struct Owned {
  int jid = -1, helper_image = -1;
  dang::native::LaunchedProcess helper, daemon;
  std::string root;
  bool Stop(dang::native::LaunchedProcess& child) {
    if (child.descriptor < 0) return child.pid == -1;
    std::string error;
    if (!dang::native::StopProcessDescriptor(child.descriptor, 3s, &error)) return false;
    std::vector<dang::native::ClockProcess> stale{{"stale", 42, 0}};
    if (dang::native::ReadOtherHostClockProcesses(child, &stale, &error) || !stale.empty())
      return false; // An exited procdesc must never authorize an exemption.
    return dang::native::ReleaseExitedProcess(&child, &error);
  }
  ~Owned() {
    // Test-only emergency cleanup, never a production automatic escalation.
    for (auto* child : {&daemon, &helper}) {
      if (child->descriptor >= 0) {
        std::string error;
        (void)dang::native::SignalProcessDescriptor(child->descriptor, dang::native::ProcessSignal::kKill, &error);
        (void)dang::native::WaitForProcessDescriptorExit(child->descriptor, 3s, &error);
        (void)dang::native::ReleaseExitedProcess(child, &error);
      }
    }
    if (jid > 0 && jail_remove(jid) < 0) std::cerr << "owned VNET cleanup failed\n";
    if (helper_image >= 0) close(helper_image);
    if (!root.empty()) std::filesystem::remove_all(root);
  }
  bool RunHelper(const std::string& executable, const std::string& mode,
      const std::string& marker, std::chrono::milliseconds timeout, std::string* error) {
    std::filesystem::remove(marker);  // Exact file in our private scratch tree.
    std::filesystem::remove(marker + ".error");
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    if (!dang::native::LaunchProcessDescriptor(helper_image, {executable, mode, marker},
                                               3s, &helper, error, jid)) return false;
    while (!std::filesystem::exists(marker) && std::chrono::steady_clock::now() < deadline) {
      bool alive = false;
      if (!dang::native::ProcessDescriptorAlive(helper.descriptor, &alive, error) || !alive) break;
      std::this_thread::sleep_for(10ms);
    }
    const bool observed = std::filesystem::exists(marker);
    // A client that received an actual reply is still not the server owner.
    // Helper closes its probe socket before publishing, then remains alive.
    std::vector<dang::native::UdpBinding> bindings;
    if (observed && mode == "--probe" &&
        (!dang::native::ReadOwnedUdpBindings(helper, &bindings, error) ||
         dang::native::HasLoopbackUdpBinding(bindings, "127.0.0.1", 123))) {
      const bool stopped = Stop(helper);
      if (stopped) *error = "responsive NTP client must not own server binding";
      return false;
    }
    if (observed && mode == "--probe" && daemon.pid > 0) {
      // Exempting a live client must not exempt another process in the same
      // jail. The actual ntpd remains a competitor unless its clock denial is
      // independently verified; no process-name or namespace-wide whitelist.
      std::vector<dang::native::ClockProcess> others, server;
      if (!dang::native::ReadOtherHostClockProcesses(helper, &others, error)) {
        (void)Stop(helper); return false;
      }
      for (const auto& process : others)
        if (process.pid == daemon.pid) server.push_back(process);
      std::string veto;
      if (server.size() != 1 || dang::native::RefuseKnownClockAgents(server, {}, &veto)) {
        (void)Stop(helper);
        *error = "owned client exemption incorrectly removed server veto"; return false;
      }
    }
    if (!Stop(helper)) { *error = "owned probe helper stop failed"; return false; }
    if (!observed) {
      std::ifstream diagnostic(marker + ".error");
      const std::string detail{std::istreambuf_iterator<char>(diagnostic), std::istreambuf_iterator<char>()};
      *error = "isolated NTP helper did not acknowledge readiness: " + detail;
    }
    return observed;
  }
};
std::string Read(const std::string& path) {
  std::ifstream input(path);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
/** All native storage borrowed by the lifecycle/probe has one strong owner.
 * Reverse destruction removes decorators before lifecycle, pinned deployment
 * descriptors and test-owned process/jail storage. No shared-pointer cycle:
 * the stored readiness callback captures a raw pointer into its own bundle.
 */
struct Dependencies {
  Owned owned;
  dang::ntp::NtpdDeployment deployment;
  std::string helper_program;
  unsigned failed_probes = 0;
  std::unique_ptr<dang::ntp::ProcessTimeService> lifecycle;
  std::unique_ptr<dang::ntp::ReadyTimeService> service;
};
/** Retained C callback cookie; no STL ownership object crosses module boundary.
 * Only the fixture anchor keeps this cookie/resources after setup releases them.
 */
struct NativeCookie {
  std::shared_ptr<Dependencies> resources;
  unsigned references = 1;
  std::string error;
};
void RetainCookie(void* value) { ++static_cast<NativeCookie*>(value)->references; }
void ReleaseCookie(void* value) {
  auto* cookie = static_cast<NativeCookie*>(value);
  if (--cookie->references == 0) delete cookie;
}
int CookieActive(void* value, int* active, const char** error) {
  auto& cookie = *static_cast<NativeCookie*>(value); bool observed = false;
  const bool ok = cookie.resources->service->Active(&observed, &cookie.error);
  *active = observed ? 1 : 0; *error = cookie.error.c_str(); return ok;
}
int CookieSetActive(void* value, int active, const char** error) {
  auto& cookie = *static_cast<NativeCookie*>(value);
  const bool ok = cookie.resources->service->SetActive(active != 0, &cookie.error);
  *error = cookie.error.c_str(); return ok;
}
int CookieProbe(void* value, int timeout, unsigned* leap, unsigned* stratum,
                int* synchronized, const char** error) {
  auto& cookie = *static_cast<NativeCookie*>(value);
  const auto marker = cookie.resources->owned.root + "/response";
  bool ok = cookie.resources->owned.RunHelper(cookie.resources->helper_program,
      "--probe", marker, std::chrono::milliseconds(timeout), &cookie.error);
  if (ok) {
    std::ifstream input(marker);
    ok = static_cast<bool>(input >> *leap >> *stratum >> *synchronized);
    if (!ok) cookie.error = "invalid owned-bootstrap readiness observation";
  }
  *error = cookie.error.c_str(); return ok;
}
/** Real loaded callbacks, using only prevalidated private-VNET resources.
 * The special registration export is fixture bootstrap, never a host feature.
 * Returns with the daemon explicitly stopped; caller removes the owned jail.
 */
bool LoadedOwner(const char* module_path, std::shared_ptr<Dependencies>& resources,
                 const std::string& envelope, bool owned_bootstrap = false) {
  void* module = dlopen(module_path, RTLD_NOW | RTLD_LOCAL);
  if (!module) { std::cerr << dlerror() << '\n'; return false; }
  auto registration = reinterpret_cast<NtpRegisterNativeOwnerFixture>(dlsym(module, "dang_ntp_fixture_register_native"));
  auto register_owned = reinterpret_cast<NtpRegisterOwnedBootstrapFixture>(dlsym(module, "dang_ntp_fixture_register_owned"));
  auto initialize = reinterpret_cast<DangPluginInitV10>(dlsym(module, "dang_plugin_init_v10"));
  auto calls = reinterpret_cast<unsigned(*)()>(dlsym(module, "dang_ntp_fixture_calls"));
  auto pending = reinterpret_cast<int(*)()>(dlsym(module, "dang_ntp_fixture_pending"));
  auto recover = reinterpret_cast<int(*)()>(dlsym(module, "dang_ntp_fixture_recover"));
  auto shutdown = reinterpret_cast<int(*)()>(dlsym(module, "dang_ntp_fixture_shutdown"));
  auto refuse = reinterpret_cast<void(*)(int)>(dlsym(module, owned_bootstrap
      ? "dang_ntp_fixture_refuse_probe" : "dang_ntp_fixture_refuse_stop"));
  auto activity = reinterpret_cast<int(*)()>(dlsym(module, "dang_ntp_fixture_activity"));
  if (!registration || !register_owned || !initialize || !calls || !pending || !recover || !shutdown || !refuse || !activity) return false;
  const auto file = resources->owned.root + "/managed.conf";
  auto* cookie = new NativeCookie{resources, 1, {}};
  NtpNativeOwnerFixtureV1 input{file.c_str(), envelope.c_str(), cookie, RetainCookie,
                               ReleaseCookie, CookieActive, CookieSetActive};
  NtpOwnedBootstrapFixtureV1 policy{resources->owned.root.c_str(), envelope.c_str(),
      resources->owned.jid, cookie, RetainCookie, ReleaseCookie, CookieProbe};
  bool registered = false;
  if (owned_bootstrap) {
    auto incomplete = policy; incomplete.probe = nullptr;
    if (register_owned(&incomplete) || cookie->references != 1) { ReleaseCookie(cookie); return false; }
    registered = register_owned(&policy) != 0;
    if (registered && (register_owned(&policy) || registration(&input))) { ReleaseCookie(cookie); return false; }
  } else {
    auto incomplete = input; incomplete.active = nullptr;
    if (registration(&incomplete) || cookie->references != 1) { ReleaseCookie(cookie); return false; }
    registered = registration(&input) != 0;
    if (registered && registration(&input)) { ReleaseCookie(cookie); return false; }
  }
  ReleaseCookie(cookie);
  if (!registered) return false;
  const auto initial_image = Read(file);
  if (owned_bootstrap) refuse(1); // Constructor must not call readiness.
  const auto* table = initialize(); if (!table) return false;
  if (registration(&input) || register_owned(&policy)) return false;  // Owner cannot change after initialization.
  if (owned_bootstrap && (calls() != 0 || activity() != 0 || Read(file) != initial_image)) return false;
  refuse(0);
  std::weak_ptr<Dependencies> retained = resources;
  resources.reset(); // Module context now pins lifecycle, descriptors, jail and probe.
  if (retained.expired()) return false;
  const auto& base = table->v9.v8.v7.v6.v5.v4.v3.v2.v1;
  const auto& hardware = table->v9.v8.v7.v6.v5.v4;
  const std::string before = "<config><ntp xmlns=\"urn:ietf:params:xml:ns:yang:ietf-ntp\"/></config>";
  const std::string proposed = "<config><ntp xmlns=\"urn:ietf:params:xml:ns:yang:ietf-ntp\"><unicast-configuration><address>127.0.0.2</address><type>uc-server</type></unicast-configuration></ntp></config>";
  std::string accepted;
  DangPluginErrorV1 error{};
  for (bool accept : {true, false}) {
    DangTransactionV1 transaction{accept ? before.c_str() : proposed.c_str(),
                                accept ? proposed.c_str() : before.c_str(), "[]"};
    void* prepared = nullptr;
    struct ReleasePrepared {
      const DangPluginV1& base;
      void*& prepared;
      ~ReleasePrepared() { if (prepared) base.release(base.context, prepared); }
    } release_prepared{base, prepared};
    if (!base.prepare(base.context, &transaction, &prepared, &error) ||
        !base.validate(base.context, prepared, &error)) return false;
    std::vector<std::string> ids;
    for (std::size_t i = 0; i < hardware.hardware_action_count(base.context, prepared); ++i) {
      DangHardwareActionV1 action{};
      if (!hardware.hardware_action_at(base.context, prepared, i, &action, &error)) return false;
      ids.emplace_back(action.action_id);
      if (!hardware.apply_hardware_action(base.context, prepared, ids.back().c_str(), &error)) return false;
    }
    if (ids.empty()) return false;
    if (!accept) {
      refuse(1);
      if (hardware.rollback_hardware_action(base.context, prepared, ids.back().c_str(), &error)) return false;
    }
    const auto count = calls(); const auto image = Read(file);
    const auto outcome = accept ? DANG_PREPARED_ACCEPTED_V1 : DANG_PREPARED_RECOVERY_REQUIRED_V1;
    if (!table->prepared_outcome(base.context, prepared, outcome, &error) ||
        !table->prepared_outcome(base.context, prepared, outcome, &error) ||
        table->prepared_outcome(base.context, prepared, DANG_PREPARED_ABORTED_V1, &error)) return false;
    base.release(base.context, prepared);
    prepared = nullptr;
    if (calls() != count || Read(file) != image || retained.expired()) return false;
    if (accept) { accepted = image; if (pending() || activity() != 1) return false; }
    else {
      void* blocked = nullptr;
      if (!pending() || shutdown() || recover() || base.prepare(base.context, &transaction, &blocked, &error)) return false;
      refuse(0);
      if (!recover() || pending() || Read(file) != accepted || activity() != 1) return false;
    }
  }
  if (!shutdown() || activity() != 0) return false;
  // Reacquire solely for explicit test jail cleanup after observed native stop.
  resources = retained.lock(); if (!resources) return false;
  dlclose(module);
  std::cout << (owned_bootstrap
      ? "PASS: module-created pinned native owner passes loaded acceptance, failed readiness undo and recovery\n"
      : "PASS: loaded v10 callbacks retain real native owner through acceptance, failed undo and recovery\n");
  return true;
}
}
int main(int argc, char** argv) {
  if (geteuid() != 0 || argv[0][0] != '/') return 2;
  if (argc == 3 && (std::string(argv[1]) == "--loopback" || std::string(argv[1]) == "--probe")) return Helper(argv[1], argv[2]);
  const bool owned_bootstrap = argc == 3 && std::string(argv[2]) == "--owned-bootstrap";
  if ((argc != 1 && argc != 2 && !owned_bootstrap) || Jailed()) return 2;
  if (argc > 1 && argv[1][0] != '/') return 2; // Root test loads only an explicit absolute module path.
  auto dependencies = std::make_shared<Dependencies>();
  auto& owned = dependencies->owned;
  dependencies->helper_program = argv[0];
  char pattern[] = "/tmp/dang-ntpd-vnet-XXXXXX";
  const char* root = mkdtemp(pattern);
  if (!root) return 1;
  owned.root = root;
  owned.helper_image = open(argv[0], O_RDONLY | O_CLOEXEC);
  owned.jid = Create("dang-ntpd-vnet-" + std::to_string(getpid()));
  if (owned.jid <= 0 || owned.helper_image < 0) return 1;
  std::string error;
  if (!owned.RunHelper(argv[0], "--loopback", owned.root + "/loopback", 4s, &error)) {
    std::cerr << error << '\n'; return 1;
  }
  // This policy envelope is test-only, not modeled production configuration.
  // With no attached NICs/routes and no upstreams, only a same-VNET loopback
  // query can reach this daemon. Never use -g/-G or enable a jail clock grant.
  const std::string envelope = "interface ignore all\ninterface listen 127.0.0.1\n"
      "restrict default ignore\nrestrict 127.0.0.1\ndisable monitor\n";
  dang::ntp::Config model; model.present = true;
  std::string fragment, path;
  if (!dang::ntp::RenderNtpdConfig(model, &fragment, &error, &path)) return 1;
  const std::string original = envelope + fragment;
  const std::string config_path = owned.root + "/managed.conf";
  std::ofstream(config_path) << original;
  if (chmod(config_path.c_str(), 0640) < 0) return 1;
  auto& deployment = dependencies->deployment;
  if (!dang::ntp::PrepareNtpdDeployment("/usr/sbin/ntpd", owned.root, 0, true, &deployment, &error)) {
    std::cerr << error << '\n'; return 1;
  }
  dependencies->lifecycle = std::make_unique<dang::ntp::ProcessTimeService>(
      deployment.executable, deployment.arguments, owned.daemon, 3s, owned.jid);
  auto& failed_probes = dependencies->failed_probes;
  auto probe = [resources = dependencies.get()](const std::string&, std::uint16_t, std::chrono::milliseconds timeout,
                   dang::ntp::NtpReadiness* result, std::string* diagnostic) {
    if (resources->failed_probes > 0) { --resources->failed_probes; *diagnostic = "injected activation readiness failure"; return false; }
    const auto marker = resources->owned.root + "/response";
    if (!resources->owned.RunHelper(resources->helper_program, "--probe", marker, timeout, diagnostic)) return false;
    std::ifstream input(marker);
    if (!(input >> result->leap_indicator >> result->stratum >> result->synchronized)) {
      *diagnostic = "invalid isolated readiness observation"; return false;
    }
    return true;
  };
  dependencies->service = std::make_unique<dang::ntp::ReadyTimeService>(
      *dependencies->lifecycle, "127.0.0.1", 123, 8s, probe);
  auto& service = *dependencies->service;
  if (!service.SetActive(true, &error)) { std::cerr << error << '\n'; return 1; }
  std::cout << "PASS: actual base ntpd responds only through private-VNET loopback probe\n";
  std::cout << "Observed leap/stratum/synchronized: " << Read(owned.root + "/response") << '\n';
  // A responsive endpoint alone is insufficient. Inspect the actual child and
  // refuse forged launch identities without ever signaling their numeric PID.
  std::vector<dang::native::UdpBinding> bindings;
  if (!dang::native::ReadOwnedUdpBindings(owned.daemon, &bindings, &error) ||
      !dang::native::HasLoopbackUdpBinding(bindings, "127.0.0.1", 123) ||
      dang::native::HasLoopbackUdpBinding(bindings, "127.0.0.1", 124)) {
    std::cerr << error << '\n'; return 1;
  }
  auto forged = owned.daemon; ++forged.pid;
  if (dang::native::ReadOwnedUdpBindings(forged, &bindings, &error) || !bindings.empty()) return 1;
  std::cout << "PASS: exact procdesc child owns UDP binding; wrong port and forged PID refused\n";
  // Host-wide visibility is read-only. Identify our exact real daemon, then
  // prove only its verified denied-clock jail permits exclusion. Do not stop
  // normal host agents or assume the complete host snapshot is conflict-free.
  std::vector<dang::native::ClockProcess> snapshot, ours;
  if (!dang::native::ReadHostClockProcesses(&snapshot, &error)) return 1;
  for (const auto& process : snapshot)
    if (process.pid == owned.daemon.pid) ours.push_back(process);
  if (ours.size() != 1 || ours.front().name != "ntpd" || ours.front().jail != owned.jid ||
      !dang::native::RefuseKnownClockAgents(ours, dang::native::ValidateClockDeniedJail, &error) ||
      dang::native::RefuseKnownClockAgents(ours, {}, &error)) return 1;
  std::cout << "PASS: native process snapshot identifies ntpd; exclusion requires verified clock-denied jail\n";
  std::vector<dang::native::ClockProcess> others;
  if (!dang::native::ReadOtherHostClockProcesses(owned.daemon, &others, &error)) return 1;
  bool parent_visible = false;
  for (const auto& process : others) {
    if (process.pid == owned.daemon.pid) return 1;
    if (process.pid == getpid()) parent_visible = true;
  }
  if (!parent_visible || dang::native::ReadOtherHostClockProcesses(forged, &others, &error) ||
      !others.empty()) return 1;
  std::cout << "PASS: repeated host snapshot excludes only exact owned child; forged exemption refused\n";
  if (argc == 2 || owned_bootstrap) {
    if (owned_bootstrap && !service.SetActive(false, &error)) return 1;
    if (!LoadedOwner(argv[1], dependencies, envelope, owned_bootstrap)) return 1;
    if (!owned.Stop(owned.helper) || jail_remove(owned.jid) < 0) return 1;
    owned.jid = -1;
    std::cout << "PASS: loaded native owner stopped/reaped; private VNET removed\n";
    return 0;
  }
  dang::ntp::UnicastAssociation association;
  association.address = "127.0.0.2";
  association.type = "uc-server";
  model.unicast.push_back(association);
  if (!dang::ntp::RenderNtpdConfig(model, &fragment, &error, &path)) return 1;
  const std::string changed = envelope + fragment;
  dang::ntp::NtpdTransaction transaction(service);
  if (!transaction.Capture(config_path, &error) || !transaction.Apply(changed, &error) ||
      Read(config_path) != changed || !transaction.Rollback(&error) || Read(config_path) != original) {
    std::cerr << error << '\n'; return 1;
  }
  struct stat restored{};
  if (stat(config_path.c_str(), &restored) < 0 || (restored.st_mode & 0777) != 0640 ||
      restored.st_uid != 0) return 1;
  std::cout << "PASS: real stop/install/start and rollback restore configuration bytes/readiness\n";
  dang::ntp::NtpdTransaction rejected(service);
  if (!rejected.Capture(config_path, &error)) return 1;
  failed_probes = 1;
  if (rejected.Apply(changed, &error) || rejected.recovery_pending() || Read(config_path) != original) return 1;
  bool active = false;
  if (!service.Active(&active, &error) || !active) return 1;
  std::cout << "PASS: injected post-start readiness failure compensates real daemon and file\n";
  dang::ntp::NtpdTransaction pending(service);
  if (!pending.Capture(config_path, &error)) return 1;
  failed_probes = 2;  // Forward activation and original-image restart both fail.
  if (pending.Apply(changed, &error) || !pending.recovery_pending() ||
      Read(config_path) != original || !pending.Rollback(&error) || pending.recovery_pending()) return 1;
  std::cout << "PASS: failed recovery readiness retains checkpoint and explicit retry succeeds\n";
  dang::ntp::NtpdTransaction removed(service);
  if (!removed.Capture(config_path, &error) || !removed.Apply({}, &error) ||
      std::filesystem::exists(config_path) || !service.Active(&active, &error) || active ||
      !removed.Rollback(&error) || Read(config_path) != original ||
      !service.Active(&active, &error) || !active) return 1;
  std::cout << "PASS: configuration removal remains stopped, rollback restores image and readiness\n";
  dang::ntp::Config previous; previous.present = true;
  const auto actions = dang::ntp::PlanChanges(previous, model);
  std::vector<dang::ntp::AdapterCheckpoint> checkpoints(actions.size());
  auto adapter = dang::ntp::CreateNtpdActionAdapter({},
      std::make_unique<BorrowedService>(service), config_path, envelope);
  for (std::size_t i = 0; i < actions.size(); ++i)
    if (!adapter->ApplyAction(previous, model, actions[i], &checkpoints[i], &error, &path)) {
      std::cerr << path << ": " << error << '\n'; return 1;
    }
  if (Read(config_path) != changed) return 1;
  auto copied = checkpoints.back();
  if (adapter->RollbackAction(previous, model, actions.back(), &copied, &error, &path)) return 1;
  for (std::size_t i = actions.size(); i > 0; --i)
    if (!adapter->RollbackAction(previous, model, actions[i-1], &checkpoints[i-1], &error, &path)) return 1;
  if (Read(config_path) != original) return 1;
  adapter.reset();
  if (!service.Active(&active, &error) || !active) return 1;
  std::cout << "PASS: ordered NativeAdapter actions and owned checkpoints drive real daemon rollback\n";
  // The deployment controller survives acceptance and prepared-handle release.
  // A later explicit recovery handoff retains its before-image, not caller memory.
  auto context = std::make_shared<dang::ntp::NtpdDeploymentContext>(
      std::make_unique<BorrowedService>(service), config_path, envelope, dependencies);
  std::weak_ptr<Dependencies> retained = dependencies;
  dependencies.reset(); // The context, not main's setup variable, pins native storage.
  if (retained.expired()) return 1;
  auto lease = context->Prepare(previous, model, &error, &path);
  if (!lease) return 1;
  for (const auto& action : lease->actions()) {
    (void)action;
    if (!lease->ApplyNext(&error, &path)) return 1;
  }
  if (!lease->Complete(&error)) return 1;
  lease.reset();
  if (!context->ObserveActive(&active, &error) || !active || Read(config_path) != changed) return 1;
  lease = context->Prepare(model, previous, &error, &path);
  if (!lease) return 1;
  for (const auto& action : lease->actions()) {
    (void)action;
    if (!lease->ApplyNext(&error, &path)) return 1;
  }
  // Bookkeeping handoff must preserve the currently running daemon/file. This
  // is direct controller evidence, not a registered ABI outcome callback test.
  if (!lease->RetainRecovery(&error) || !lease->RetainRecovery(&error) ||
      !context->recovery_pending() || Read(config_path) != original ||
      !service.Active(&active, &error) || !active || lease->Complete(&error)) return 1;
  lease.reset();
  if (!context->recovery_pending() || Read(config_path) != original ||
      context->Prepare(model, previous, &error, &path) ||
      context->ObserveActive(&active, &error) || context->Shutdown(&error)) return 1;
  if (!context->Recover(&error, &path) || context->recovery_pending() ||
      Read(config_path) != changed || !context->ObserveActive(&active, &error) || !active) return 1;
  std::cout << "PASS: explicit recovery handoff preserves daemon/file across lease release and recovers\n";
  std::cout << "PASS: dependency bundle retains pinned executable, process/jail records and probe after caller release\n";
  // Exercise the same outcome guard and adapter finalization hook called by
  // the module, without claiming loaded-ABI production owner registration.
  for (bool accept : {true, false}) {
    const auto& old_config = accept ? model : previous;
    const auto& new_config = accept ? previous : model;
    auto owned_adapter = dang::ntp::CreateNtpdContextAdapter(context, old_config, new_config, &error, &path);
    if (!owned_adapter) return 1;
    const auto plan = dang::ntp::PlanChanges(old_config, new_config);
    std::vector<dang::ntp::AdapterCheckpoint> acknowledgements(plan.size());
    if (!owned_adapter->ValidateConfig(new_config, &error, &path)) return 1;
    for (std::size_t i = 0; i < plan.size(); ++i)
      if (!owned_adapter->ApplyAction(old_config, new_config, plan[i], &acknowledgements[i], &error, &path)) return 1;
    dang::ntp::PreparedOutcomeState outcome;
    const auto decision = accept ? DANG_PREPARED_ACCEPTED_V1 : DANG_PREPARED_RECOVERY_REQUIRED_V1;
    if (!outcome.Acknowledge(decision, true, plan, acknowledgements, &error, &path, owned_adapter.get()) ||
        !outcome.Acknowledge(decision, true, plan, acknowledgements, &error, &path, owned_adapter.get())) return 1;
    owned_adapter.reset(); acknowledgements.clear();
    if (accept) {
      if (Read(config_path) != original || !context->ObserveActive(&active, &error) || !active) return 1;
    } else {
      if (!context->recovery_pending() || Read(config_path) != changed || context->Shutdown(&error) ||
          !context->Recover(&error, &path) || Read(config_path) != original) return 1;
    }
  }
  std::cout << "PASS: persistent adapter outcome acceptance and recovery survive prepared release\n";
  if (!context->Shutdown(&error)) return 1;
  // The reusable bootstrap replaces ad hoc process/lifecycle assembly. Transfer
  // exclusive use only after the earlier owned daemon has stopped; construction
  // itself must not launch, probe or rewrite its existing managed file.
  dang::ntp::NtpdOwnedPolicy policy;
  policy.directory = owned.root; policy.clock_jail = owned.jid;
  policy.confinement_owner = retained.lock(); policy.probe = probe;
  policy.native_prefix = envelope; policy.allow_temporary_ancestors = true;
  auto invalid = policy; invalid.probe = {};
  if (dang::ntp::CreateOwnedNtpdContext(invalid, &error)) return 1;
  invalid = policy; invalid.confinement_owner.reset();
  if (dang::ntp::CreateOwnedNtpdContext(invalid, &error)) return 1;
  invalid = policy; invalid.clock_jail = 0;
  if (dang::ntp::CreateOwnedNtpdContext(invalid, &error)) return 1;
  invalid = policy; invalid.readiness_timeout = 0ms;
  if (dang::ntp::CreateOwnedNtpdContext(invalid, &error)) return 1;
  invalid = policy; invalid.directory = "/";
  if (dang::ntp::CreateOwnedNtpdContext(invalid, &error)) return 1;
  invalid = {}; // No extra test policy may keep the confinement anchor alive.
  auto host = policy;
  host.clock_policy = dang::ntp::NtpdClockPolicy::kHostClockDiscipline;
  host.clock_jail = 0; host.allow_temporary_ancestors = false; host.native_prefix.clear();
  unsigned admissions = 0;
  host.admit_host_clock = [&](std::string* diagnostic) {
    ++admissions; *diagnostic = "lab deliberately refuses host clock authority"; return false;
  };
  if (!dang::ntp::ValidateNtpdOwnedPolicy(host, &error) || admissions != 0 ||
      dang::ntp::CreateOwnedNtpdContext(host, &error) || admissions != 1 ||
      Read(config_path) != original) return 1;
  host = {}; // Never grant host authority or keep an extra confinement owner.
  failed_probes = 1; // Construction must not consume or call the readiness probe.
  auto native_owner = dang::ntp::CreateOwnedNtpdContext(std::move(policy), &error);
  if (!native_owner || Read(config_path) != original ||
      !native_owner->ObserveActive(&active, &error) || active || failed_probes != 1) return 1;
  failed_probes = 0;
  context.reset(); // Only the bootstrap bundle now retains confinement resources.
  if (retained.expired()) return 1;
  auto native_lease = native_owner->Prepare(previous, model, &error, &path);
  if (!native_lease) return 1;
  for (const auto& action : native_lease->actions()) {
    (void)action;
    if (!native_lease->ApplyNext(&error, &path)) return 1;
  }
  if (!native_lease->Complete(&error)) return 1;
  native_lease.reset();
  if (!native_owner->ObserveActive(&active, &error) || !active || Read(config_path) != changed) return 1;
  native_lease = native_owner->Prepare(model, previous, &error, &path);
  if (!native_lease) return 1;
  for (const auto& action : native_lease->actions()) {
    (void)action;
    if (!native_lease->ApplyNext(&error, &path)) return 1;
  }
  if (!native_lease->RetainRecovery(&error)) return 1;
  native_lease.reset();
  if (!native_owner->recovery_pending() || native_owner->Shutdown(&error) ||
      !native_owner->Recover(&error, &path) || Read(config_path) != changed ||
      !native_owner->Shutdown(&error) ||
      !native_owner->ObserveActive(&active, &error) || active) return 1;
  dependencies = retained.lock(); // Reacquire only for observed test jail cleanup.
  native_owner.reset(); if (!dependencies) return 1;
  std::cout << "PASS: reusable pinned native bootstrap is nonmutating, retains authority and explicitly recovers/stops\n";
  if (!service.SetActive(false, &error) || !owned.Stop(owned.helper) || jail_remove(owned.jid) < 0) {
    std::cerr << error << '\n'; return 1;
  }
  owned.jid = -1;
  std::cout << "PASS: owned daemon/helper stopped/reaped and private VNET removed\n"
               "No management interface or host clock change authorized; clock grants stayed denied\n";
  return 0;
}
