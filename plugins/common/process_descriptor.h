// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_COMMON_PROCESS_DESCRIPTOR_H_
#define DANG_PLUGINS_COMMON_PROCESS_DESCRIPTOR_H_
#include <chrono>
#include <string>
#include <string_view>
#include <sys/types.h>
namespace dang::native {
/** Pure bounded validation of exactly one positive Pid record in Linux pidfd
 * fdinfo against the caller's expected procfs-visible PID. Other keys are ignored;
 * missing/duplicate/malformed/mismatched identities refuse without echoing data.
 * Caller supplies genuine kernel fdinfo and separately validates descriptor type,
 * lifetime and liveness. This parser never acquires process authority itself.
 */
[[nodiscard]] bool ValidateLinuxPidfdIdentity(std::string_view snapshot,
    pid_t expected, std::string* error);
/** Explicit signals supported by a retained Linux pidfd/FreeBSD procdesc. */
enum class ProcessSignal { kTerminate, kKill };
/**
 * Observe one caller-owned native process descriptor, not a numeric PID.
 *
 * Linux callers retain a pidfd; FreeBSD callers retain the procdesc returned
 * by pdfork. Validate descriptor type/authority before interpreting readiness.
 * Linux /proc/PID directory descriptors are rejected: they can accept signals
 * but do not expose pidfd exit readiness. Invalid/unsupported descriptors or
 * observation failures are errors, never
 * guesses that a service is stopped. This observes process existence only:
 * it does not prove daemon readiness, executable identity or valid config.
 * Callers keep the descriptor open and serialize calls/close on it. Helpers
 * never close it, adopt unrelated processes, reap children or spawn commands.
 */
[[nodiscard]] bool ProcessDescriptorAlive(int fd, bool* alive,
                                         std::string* error);
/** Signal exactly the retained process. Already-exited is an idempotent result.
 * Force kill is explicit; timeout never silently escalates to it.
 */
[[nodiscard]] bool SignalProcessDescriptor(int fd, ProcessSignal signal,
                                          std::string* error);
/**
 * Observe exit within a single steady-clock deadline (0..30 seconds).
 * Interrupted polls do not extend the deadline. Timeout retains caller's
 * descriptor and requires later observation/compensation; never replay a
 * launch or assume the process has stopped because a request was sent.
 */
[[nodiscard]] bool WaitForProcessDescriptorExit(
    int fd, std::chrono::milliseconds timeout, std::string* error);
/** Request SIGTERM and acknowledge exit; no shell or automatic force kill. */
[[nodiscard]] bool StopProcessDescriptor(
    int fd, std::chrono::milliseconds timeout, std::string* error);
}  // namespace dang::native
#endif
