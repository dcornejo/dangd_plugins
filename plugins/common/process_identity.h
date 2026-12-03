// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Retained process identity contract for serialized lifecycle observers. */
#pragma once
#include <cstdint>
#include <string>
namespace dang::native {
/** Retain the originally inspected process, not merely its numeric PID.
 * Verify rechecks the frozen process/policy against current manager metadata;
 * it must refuse exit, replacement or changed expected membership, never adopt
 * a new process. Implementations own their descriptor/dependency storage.
 * Calls/destruction are serialized by the caller. Destruction releases resources
 * only, never stops/signals/reaps/restarts a process or performs recovery.
 * This contract does not imply endpoint authority, continuous execution or an
 * atomic guard against later re-exec, credential or namespace changes.
 */
class ProcessIdentity {
 public:
  ProcessIdentity() = default;
  ProcessIdentity(const ProcessIdentity&) = delete;
  ProcessIdentity& operator=(const ProcessIdentity&) = delete;
  virtual ~ProcessIdentity() = default;
  virtual bool Verify(std::uint32_t pid, const std::string& cgroup,
                       std::string* error) = 0;
  /** Observe exit of this exact retained process, independently of manager state.
   * Clear output on failure. Unknown is an error, never guessed inactivity.
   */
  virtual bool Exited(bool* exited, std::string* error) = 0;
};
}
