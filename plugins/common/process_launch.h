// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_COMMON_PROCESS_LAUNCH_H_
#define DANG_PLUGINS_COMMON_PROCESS_LAUNCH_H_
#include <sys/types.h>
#include <chrono>
#include <string>
#include <vector>
namespace dang::native {
/** Caller-owned child reference. PID is for reaping/read-only metadata/debugging,
 * never signaling; authority comes from the retained native descriptor.
 */
struct LaunchedProcess {
  int descriptor = -1;
  pid_t pid = -1;
};
/** Read-only FreeBSD clock-denial preflight, without forking or changing a jail.
 * Requires a positive jail ID and rejects either clock grant or unsupported
 * platforms/kernels. Pins/checks/closes a temporary descriptor; it is a snapshot,
 * not lifetime authority. Caller retains the jail and keeps policy unchanged.
 * Launch repeats the check with retained authority and again inside the child.
 */
[[nodiscard]] bool ValidateClockDeniedJail(int jail, std::string* error);
/**
 * Execute a caller-validated, readable ELF descriptor without a shell.
 *
 * The executable remains borrowed; output must initially be empty. Fixed argv
 * is bounded and cannot contain NULs. Scripts and set-ID executables are refused.
 * Caller separately validates file/ancestor ownership, exact argv and daemon
 * identity; this helper is not a privileged executable allowlist.
 *
 * Child receives an empty environment, / as cwd, /dev/null on standard streams,
 * default lifecycle signals, and no inherited application descriptors. Execution
 * failure is reported as errno only, without arguments. Linux child waits until
 * parent releases execution; Linux clone3 atomically creates a pidfd and
 * FreeBSD pdfork creates its procdesc. No numeric-PID signals are used and no
 * particular dangd SIGCHLD policy is assumed. Caller arranges child reaping
 * and serializes descriptor lifetime; another reaper must not close this fd.
 *
 * The post-fork exec acknowledgement wait is bounded to 1..30000 ms. Preparatory
 * filesystem/fork syscalls can incur kernel delays. Success acknowledges exec
 * and observed process existence, NOT daemon readiness/configuration acceptance.
 * Once a child exists, failures retain its output reference for explicit cleanup
 * and reaping. A timeout never silently kills or relaunches it. Descriptors use
 * close-on-exec; caller owns stop, close and reap even on a false return.
 * Linux needs clone3/CLONE_PIDFD, execveat and close_range; unsupported kernels/platforms
 * fail closed. FreeBSD launches use PD_DAEMON so closing the procdesc is not an
 * implicit force kill. This is not adoption or restart recovery of old daemons.
 * Optional freebsd_clock_jail attaches the child to a caller-owned persistent
 * FreeBSD jail before exec. Both allow.adjtime and allow.settime must be zero,
 * checked through a retained jail descriptor before fork and again inside the
 * attached child. Descriptor-based jail_get/jail_attach_jd support is required;
 * unsupported kernels fail closed. Other platforms
 * refuse a nonzero jail; negative IDs are invalid. The caller keeps this jail
 * alive and its permissions unchanged for the child's entire lifetime. This
 * denies clock privileges, not filesystem/network access or all other powers;
 * external root can change jail policy. Zero retains the unconfined default.
 * No arbitrary post-fork callback runs. Daemon-specific deployment, endpoint
 * isolation and broader privilege policy remain caller responsibilities.
 */
[[nodiscard]] bool LaunchProcessDescriptor(
    int executable_fd, const std::vector<std::string>& arguments,
    std::chrono::milliseconds timeout, LaunchedProcess* process,
    std::string* error, int freebsd_clock_jail = 0);
}  // namespace dang::native
#endif
