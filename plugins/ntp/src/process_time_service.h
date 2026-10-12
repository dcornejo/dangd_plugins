// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Foreground owned-child lifecycle, not host daemon adoption. */
#pragma once
#include "plugins/common/process_launch.h"
#include "plugins/ntp/src/time_service.h"
namespace dang::ntp {
/**
 * TimeService over exactly the foreground child created by the pinned launcher.
 * Caller supplies a separately trusted executable fd and fixed foreground argv;
 * executable and empty child record outlive this object. No existing host daemon
 * is adopted. The child record must not be modified or reaped concurrently.
 * Destruction never kills, closes or reaps: retain the record for explicit
 * shutdown/recovery even if this adapter is destroyed after an error.
 *
 * Start success acknowledges exec/process existence only; compose with
 * ReadyTimeService before transaction activation. Failed start or unexpected
 * exit blocks another start until explicit stop has observed exit and released
 * the child. Stop uses SIGTERM without force escalation, then nonblocking native
 * reap. A timeout retains authority for retry, never creates a second daemon.
 * Optional freebsd_clock_jail forwards the shared launcher's checked clock
 * privilege denial; caller owns the jail and keeps its permissions unchanged.
 * This provides no deployment trust, broader privilege policy, endpoint ownership,
 * daemon syntax validation, double-fork tracking, or crash-restart recovery.
 */
class ProcessTimeService final : public TimeService {
 public:
  ProcessTimeService(int executable, std::vector<std::string> arguments,
      native::LaunchedProcess& child, std::chrono::milliseconds timeout,
      int freebsd_clock_jail = 0);
  bool Active(bool* active, std::string* error) override;
  bool SetActive(bool active, std::string* error) override;
 private:
  bool Valid(std::string* error) const;
  int executable_;
  std::vector<std::string> arguments_;
  native::LaunchedProcess& child_;
  std::chrono::milliseconds timeout_;
  bool admitted_;
  bool failed_start_ = false;
  int clock_jail_;
};
}  // namespace dang::ntp
