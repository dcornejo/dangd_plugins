// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit cleanup of an acknowledged exited, pinned child. */
#pragma once
#include "plugins/common/process_launch.h"
namespace dang::native {
/** Observe exit, nonblocking reap through the native descriptor, then close.
 * Never signals a process. Live/unknown children retain their references.
 * ECHILD is accepted only after observed exit (another reaper or SIGCHLD policy
 * may already have collected the child). Caller serializes reaping and fd
 * lifetime. Reap/observation errors retain the record for explicit retry.
 * Once close is attempted the record is cleared, even on close error; retrying
 * a possibly reused descriptor number is unsafe.
 * Linux uses waitid(P_PIDFD); FreeBSD 15.1+ uses pdwait. Older/unsupported
 * platforms fail closed without numeric-PID lookup or signaling fallback.
 */
bool ReleaseExitedProcess(LaunchedProcess* process, std::string* error);
}  // namespace dang::native
