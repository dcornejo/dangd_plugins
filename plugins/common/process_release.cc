// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Nonblocking descriptor-based reap, only after observed exit. */
#include "plugins/common/process_release.h"
#include "plugins/common/process_descriptor.h"
#include <sys/wait.h>
#include <unistd.h>
#if defined(__FreeBSD__)
#include <sys/param.h>
#include <sys/procdesc.h>
#endif
#include <cerrno>
namespace dang::native {
bool ReleaseExitedProcess(LaunchedProcess* process, std::string* error) {
  if (error) error->clear();
  const auto fail = [error](const char* message) {
    if (error) *error = message;
    return false;
  };
  if (!process || process->descriptor < 0 || process->pid <= 0)
    return fail("missing pinned child reference for release");
  bool alive = false;
  if (!ProcessDescriptorAlive(process->descriptor, &alive, error)) return false;
  if (alive) return fail("cannot release a live pinned child");
#if defined(__linux__)
  siginfo_t info{};
  const int reaped = waitid(P_PIDFD, static_cast<id_t>(process->descriptor),
                            &info, WEXITED | WNOHANG);
  if (reaped == 0 && info.si_pid == 0)
    return fail("pinned child exit is not yet reapable");
#elif defined(__FreeBSD__) && __FreeBSD_version >= 1501000
  int status = 0;
  siginfo_t info{};
  const int reaped = pdwait(process->descriptor, &status, WEXITED | WNOHANG,
                            nullptr, &info);
  if (reaped == 0 && info.si_pid == 0)
    return fail("pinned child exit is not yet reapable");
#else
  return fail("descriptor-based child release is unsupported");
#endif
#if defined(__linux__) || (defined(__FreeBSD__) && __FreeBSD_version >= 1501000)
  if (reaped < 0 && errno != ECHILD)
    return fail("cannot reap exited pinned child");
  // close is never retried: after EINTR the number may already be reusable.
  // The owned record is relinquished once close is attempted, not preserved as
  // an invalid retry authority. No live process is ever closed by this helper.
  const int fd = process->descriptor;
  *process = {};
  if (close(fd) < 0) return fail("cannot close exited process descriptor");
  return true;
#endif
}
}  // namespace dang::native
