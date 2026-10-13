// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Native bounded process discovery and conservative clock-agent veto. */
#include "plugins/common/clock_agents.h"
#include "plugins/common/process_launch.h"
#include "plugins/common/process_descriptor.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <unistd.h>
#if defined(__FreeBSD__)
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/procdesc.h>
#endif
namespace dang::native {
namespace {
bool Fail(const char* text, std::string* error) { if (error) *error = text; return false; }
}
bool RefuseKnownClockAgents(std::span<const ClockProcess> processes,
    const std::function<bool(int, std::string*)>& denied_jail, std::string* error) {
  if (error) error->clear();
  static constexpr std::array names{"ntpd", "chronyd", "openntpd", "ntimed",
      "timesyncd", "systemd-timesyncd", "systemd-timesyn", "phc2sys", "ptp4l",
      "ntpdate", "sntp", "rdate", "ntptime", "timed", "vmtoolsd", "VBoxService", "qemu-ga"};
  for (const auto& process : processes) {
    if (process.pid < 0 || process.jail < 0 || process.name.find('\0') != std::string::npos)
      return Fail("invalid clock-agent process snapshot", error);
    if (std::find(names.begin(), names.end(), process.name) == names.end()) continue;
    if (process.pid == 0) return Fail("clock agent has invalid process identity", error);
    std::string detail;
    if (process.jail > 0 && denied_jail && denied_jail(process.jail, &detail)) continue;
    if (error) *error = "competing clock agent: " + process.name + " (pid " +
        std::to_string(process.pid) + ", jail " + std::to_string(process.jail) + ")";
    return false;
  }
  return true;
}
bool ReadHostClockProcesses(std::vector<ClockProcess>* processes, std::string* error) {
  if (error) error->clear();
  if (!processes) return Fail("missing clock process snapshot output", error);
  processes->clear();
#if defined(__FreeBSD__)
  int jailed = -1; std::size_t length = sizeof(jailed);
  if (geteuid() != 0 || sysctlbyname("security.jail.jailed", &jailed, &length, nullptr, 0) != 0 || jailed != 0)
    return Fail("host clock process visibility requires unjailed root", error);
  int mib[]{CTL_KERN, KERN_PROC, KERN_PROC_PROC};
  constexpr std::size_t limit = 16U * 1024U * 1024U;
  for (unsigned attempt = 0; attempt < 3; ++attempt) {
    std::size_t bytes = 0;
    if (sysctl(mib, 3, nullptr, &bytes, nullptr, 0) != 0 || bytes > limit)
      return Fail("cannot size bounded host process snapshot", error);
    // Kernel size queries may include growth slack not divisible by a record.
    const auto count = bytes / sizeof(kinfo_proc) + 16U;
    if (count > limit / sizeof(kinfo_proc)) return Fail("host process snapshot exceeds bound", error);
    std::vector<kinfo_proc> snapshot(count);
    bytes = snapshot.size() * sizeof(kinfo_proc);
    if (sysctl(mib, 3, snapshot.data(), &bytes, nullptr, 0) != 0) {
      if (errno == ENOMEM) continue;
      return Fail("cannot read complete host process snapshot", error);
    }
    if (bytes == 0 || bytes > snapshot.size() * sizeof(kinfo_proc) || bytes % sizeof(kinfo_proc) != 0)
      return Fail("host process snapshot has invalid record size", error);
    std::vector<ClockProcess> prepared;
    for (std::size_t i = 0; i < bytes / sizeof(kinfo_proc); ++i) {
      const auto& record = snapshot[i];
      const auto size = strnlen(record.ki_comm, sizeof(record.ki_comm));
      if (record.ki_structsize != static_cast<int>(sizeof(kinfo_proc)) || size == sizeof(record.ki_comm) ||
          record.ki_pid < 0 || record.ki_jid < 0)
        return Fail("host process snapshot ABI or identity mismatch", error);
      prepared.push_back({std::string(record.ki_comm, size), record.ki_pid, record.ki_jid});
    }
    *processes = std::move(prepared); return true;
  }
  return Fail("host process snapshot kept growing; admission refused", error);
#else
  return Fail("native host clock process discovery requires FreeBSD", error);
#endif
}
bool CheckHostClockAgents(std::string* error) {
  std::vector<ClockProcess> processes;
  return ReadHostClockProcesses(&processes, error) &&
      RefuseKnownClockAgents(processes, ValidateClockDeniedJail, error);
}
bool ReadOtherHostClockProcesses(const LaunchedProcess& owned,
    std::vector<ClockProcess>* processes, std::string* error) {
  if (error) error->clear();
  if (!processes) return Fail("missing other-clock-process output", error);
  processes->clear();
  // Only the canonical empty launch record means there is no child. Partial
  // records must not silently disable identity checks during recovery.
  if (owned.descriptor == -1 && owned.pid == -1)
    return ReadHostClockProcesses(processes, error);
  if (owned.descriptor < 0 || owned.pid <= 0)
    return Fail("invalid owned clock-agent launch record", error);
#if defined(__FreeBSD__)
  pid_t pid = -1;
  if (pdgetpid(owned.descriptor, &pid) != 0 || pid != owned.pid)
    return Fail("owned clock-agent procdesc identity mismatch", error);
  bool alive = false;
  if (!ProcessDescriptorAlive(owned.descriptor, &alive, error)) return false;
  if (!alive) return Fail("owned clock agent exited before inspection", error);
  std::vector<ClockProcess> snapshot;
  if (!ReadHostClockProcesses(&snapshot, error)) return false;
  if (std::count_if(snapshot.begin(), snapshot.end(),
      [pid](const ClockProcess& process) { return process.pid == pid; }) != 1)
    return Fail("owned clock agent is missing or duplicated in host snapshot", error);
  // Metadata PID is read-only, derived from a retained native process reference,
  // and never used for a signal. A later exit invalidates this entire snapshot.
  std::erase_if(snapshot, [pid](const ClockProcess& process) { return process.pid == pid; });
  if (!ProcessDescriptorAlive(owned.descriptor, &alive, error)) return false;
  if (!alive) return Fail("owned clock agent exited during inspection", error);
  *processes = std::move(snapshot); return true;
#else
  return Fail("native owned clock-agent discovery requires FreeBSD", error);
#endif
}
bool CheckHostClockAgents(const LaunchedProcess& owned, std::string* error) {
  std::vector<ClockProcess> processes;
  return ReadOtherHostClockProcesses(owned, &processes, error) &&
      RefuseKnownClockAgents(processes, ValidateClockDeniedJail, error);
}
}
