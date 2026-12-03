// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_COMMON_SYSTEMD_UNIT_H_
#define DANG_PLUGINS_COMMON_SYSTEMD_UNIT_H_
#include <cstdint>
#include <chrono>
#include <string>
#include <string_view>
#include <vector>
namespace dang::native {
enum class UnitOperation { kStart, kStop, kReloadOrRestart };
/** Conservative exact service names for inhibition policy, never a glob/path.
 * Reject NUL, escapes, whitespace and non-ASCII input before native bus access.
 * Intentionally narrower than systemd's complete escaped-name grammar.
 */
inline bool ValidSystemdFenceUnit(std::string_view unit) {
  if (unit.size() <= 8 || unit.size() > 255 || !unit.ends_with(".service")) return false;
  for (const char c : unit)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '@' || c == ':'))
      return false;
  return true;
}
/** Persistent mask plus stable nonrunning state only. Disabled/static units
 * can still start; runtime masks disappear on reboot. This predicate evaluates
 * observed metadata only, not competing process absence or all aliases.
 */
inline bool PersistentSystemdFenceState(std::string_view file_state,
    std::string_view active_state, std::string_view load_state) {
  return file_state == "masked" && load_state == "masked" &&
         (active_state == "inactive" || active_state == "failed");
}
/** Verify an exact competing service is persistently masked and nonrunning.
 * Read-only native D-Bus calls observe mask, ActiveState/LoadState, then mask again.
 * Require loaded state masked too: a disk mask alone may leave stale manager policy.
 * Missing/unknown/transitional state fails closed. No stop, mask, unmask, reload
 * or configuration repair occurs. Default method-call budget is five seconds
 * across all D-Bus calls, not an atomic snapshot. Operator supplies the complete
 * list of competing units/aliases and manages persistent masks separately.
 * A privileged unmask, direct executable launch, alternate/transient unit or
 * separate manager bypasses this check; agent scans/authority policy remain
 * required. This is not proof that already-running child processes are absent.
 */
bool SystemdUnitStartInhibited(std::string_view unit, std::string* error);
/** As above with a 1..30000 ms aggregate D-Bus budget. Connection setup/kernel
 * scheduling and caller callbacks are not preemptible deadlines. Checks the
 * remaining budget before each method; over-budget replies cannot grant admission.
 */
bool SystemdUnitStartInhibited(std::string_view unit, std::chrono::milliseconds timeout,
                              std::string* error);
/** Configured command returned by the native systemd Service interface. */
struct UnitCommand {
  std::string executable;
  std::vector<std::string> arguments;
  bool ignore_failure = false;
};
/** Read structured ExecStart commands without invoking a command-line tool. */
bool SystemdExecStart(std::string_view unit, std::vector<UnitCommand>* commands,
                      std::string* error);
/** Native metadata used to reject unreviewed service execution overrides. */
struct UnitPolicy {
  std::string fragment_path, type, user, group, restart, control_group;
  bool auxiliary_commands = false;
  bool drop_ins = false;
  bool environment = false;
  bool filesystem_override = false;
  bool privileged_start_flags = false;
  bool no_new_privileges = false;
  std::uint64_t capability_bounding_set = 0;
  std::uint32_t main_pid = 0;
};
/** Read service policy, MainPID and ControlGroup through native D-Bus properties.
 * ControlGroup can be empty for an inactive service; it is not a pinned kernel
 * cgroup identity. Callers must compare it with live membership separately.
 */
bool SystemdUnitPolicy(std::string_view unit, UnitPolicy* policy,
                       std::string* error);
/** Read stable active/inactive/failed state; reject transitional states. */
bool SystemdUnitActive(std::string_view unit, bool* active, std::string* error);
/** Read native Unit.Id through the resolved, retained unit object. Output is
 * empty on failure. Input must be a conservative exact service name; aliases
 * may resolve to a different canonical name, which callers must not confuse
 * with authority over the requested name. Does not start or stop a unit.
 * A name snapshot is not a pinned executable/process or a reload/unload fence.
 */
bool SystemdCanonicalService(std::string_view unit, std::string* canonical, std::string* error);
/** Await the exact job and observed state; failure may still mutate service. */
bool ChangeSystemdUnit(std::string_view unit, UnitOperation operation,
                       std::string* error);
}  // namespace dang::native
#endif
