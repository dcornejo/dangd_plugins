// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit root-only FreeBSD jail launch test, no clock-setting calls.
 * A temporary persistent jail has IP4/IP6 disabled and host filesystem root;
 * this tests clock privilege denial, not general filesystem confinement.
 * Only a harmless fixture executes. Jail lifetime/permission cleanup is owned
 * here; no pre-existing jail, interface, service or clock is modified.
 */
#include <sys/param.h>
#include <sys/jail.h>
#include <sys/uio.h>
#include <fcntl.h>
#include <unistd.h>
#include <filesystem>
#include <iostream>
#include <thread>
#include "plugins/ntp/src/process_time_service.h"
#include "plugins/common/process_descriptor.h"
#include "plugins/common/process_release.h"
namespace {
int Create(const std::string& name) {
  // Boolean jail_set options are presence flags: integer zero passed to a
  // positive name does NOT disable it. Use the explicit negative option names.
  char n[] = "name", p[] = "path", slash[] = "/", persist[] = "persist";
  char a[] = "allow.noadjtime", s[] = "allow.nosettime", v4[] = "ip4", v6[] = "ip6";
  int disabled = JAIL_SYS_DISABLE;
  iovec parameters[] = {{n,sizeof(n)}, {const_cast<char*>(name.c_str()),name.size()+1},
    {p,sizeof(p)}, {slash,sizeof(slash)}, {persist,sizeof(persist)}, {nullptr,0},
    {a,sizeof(a)}, {nullptr,0}, {s,sizeof(s)}, {nullptr,0},
    {v4,sizeof(v4)}, {&disabled,sizeof(disabled)}, {v6,sizeof(v6)}, {&disabled,sizeof(disabled)}};
  return jail_set(parameters, 14, JAIL_CREATE);
}
bool Permissions(int jid, int adjust, int set) {
  // Mutate only this owned empty test jail, never a deployment or running child.
  char j[] = "jid";
  std::string a = adjust ? "allow.adjtime" : "allow.noadjtime";
  std::string s = set ? "allow.settime" : "allow.nosettime";
  iovec parameters[] = {{j,sizeof(j)}, {&jid,sizeof(jid)},
                       {a.data(),a.size()+1}, {nullptr,0},
                       {s.data(),s.size()+1}, {nullptr,0}};
  return jail_set(parameters, 6, JAIL_UPDATE) == jid;
}
struct Cleanup {
  int jid = -1, executable = -1;
  dang::native::LaunchedProcess child;
  std::string root;
  ~Cleanup() {
    std::string error;
    if (child.descriptor >= 0) {
      (void)dang::native::SignalProcessDescriptor(child.descriptor, dang::native::ProcessSignal::kKill, &error);
      (void)dang::native::WaitForProcessDescriptorExit(child.descriptor, std::chrono::seconds(3), &error);
      (void)dang::native::ReleaseExitedProcess(&child, &error);
    }
    if (jid > 0 && jail_remove(jid) < 0) std::cerr << "test jail cleanup failed\n";
    if (executable >= 0) close(executable);
    if (!root.empty()) std::filesystem::remove_all(root);
  }
};
}
int main(int argc, char** argv) {
  using namespace std::chrono_literals;
  if (argc != 2 || geteuid() != 0 || argv[1][0] != '/') return 2;
  Cleanup owned;
  char pattern[] = "/tmp/dang-clock-jail-XXXXXX";
  const char* root = mkdtemp(pattern);
  if (!root) return 1;
  owned.root = root;
  owned.executable = open(argv[1], O_RDONLY | O_CLOEXEC);
  owned.jid = Create("dang-clock-test-" + std::to_string(getpid()));
  if (owned.jid <= 0 || owned.executable < 0) return 1;
  const std::string ready = owned.root + "/ready";
  std::string error;
  dang::ntp::ProcessTimeService service(owned.executable,
      {argv[1], ready, "--clock-jail"}, owned.child, 3s, owned.jid);
  if (!dang::native::ValidateClockDeniedJail(owned.jid, &error) ||
      !service.SetActive(true, &error)) { std::cerr << error << '\n'; return 1; }
  const auto deadline = std::chrono::steady_clock::now() + 3s;
  while (!std::filesystem::exists(ready) && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(5ms);
  if (!std::filesystem::exists(ready) || !service.SetActive(false, &error)) {
    std::cerr << error << '\n'; return 1;
  }
  std::cout << "PASS: child attested jailed state; launcher checked clock denial; child stopped/reaped\n";
  for (const auto& permissions : {std::pair{1,0}, std::pair{0,1}}) {
    if (!Permissions(owned.jid, permissions.first, permissions.second) ||
        dang::native::ValidateClockDeniedJail(owned.jid, &error) ||
        service.SetActive(true, &error) || owned.child.descriptor != -1 || owned.child.pid != -1)
      return 1;
    if (!service.SetActive(false, &error)) return 1;
  }
  if (!Permissions(owned.jid, 0, 0)) return 1;
  // Explicit removal is checked before the successful test result, not only
  // left to the fallback destructor. No created jail is intentionally retained.
  if (jail_remove(owned.jid) < 0) return 1;
  owned.jid = -1;
  std::cout << "PASS: each clock grant refused before fork; owned jail removed\n"
               "No time daemon or clock-setting syscall used\n";
  return 0;
}
