// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Pinned foreground lifecycle with explicit failure compensation. */
#include "plugins/ntp/src/process_time_service.h"
#include "plugins/common/process_descriptor.h"
#include "plugins/common/process_release.h"
#include <utility>
namespace dang::ntp {
namespace {
bool Fail(const char* message, std::string* error) {
  if (error) *error = message;
  return false;
}
}
ProcessTimeService::ProcessTimeService(int executable,
    std::vector<std::string> arguments, native::LaunchedProcess& child,
    std::chrono::milliseconds timeout, int freebsd_clock_jail)
    : executable_(executable), arguments_(std::move(arguments)), child_(child),
      timeout_(timeout), admitted_(child.descriptor == -1 && child.pid == -1),
      clock_jail_(freebsd_clock_jail) {}
bool ProcessTimeService::Valid(std::string* error) const {
  return (admitted_ && executable_ >= 0 && timeout_.count() >= 1 &&
          timeout_.count() <= 30000) ||
      Fail("invalid owned-process time-service policy", error);
}
bool ProcessTimeService::Active(bool* active, std::string* error) {
  if (error) error->clear();
  if (!active) return Fail("missing process activity output", error);
  *active = false;
  if (!Valid(error)) return false;
  if (child_.descriptor < 0) {
    if (child_.pid != -1) return Fail("child has no native observation authority", error);
    return true;
  }
  return native::ProcessDescriptorAlive(child_.descriptor, active, error);
}
bool ProcessTimeService::SetActive(bool active, std::string* error) {
  if (error) error->clear();
  if (!Valid(error)) return false;
  if (!active) {
    if (child_.descriptor < 0) {
      if (child_.pid != -1) return Fail("child has no native stop authority", error);
      failed_start_ = false;
      return true;
    }
    if (!native::StopProcessDescriptor(child_.descriptor, timeout_, error) ||
        !native::ReleaseExitedProcess(&child_, error)) return false;
    failed_start_ = false;
    return true;
  }
  if (failed_start_) return Fail("failed process launch requires explicit stop recovery", error);
  if (child_.descriptor >= 0) {
    bool alive = false;
    if (!Active(&alive, error)) return false;
    return alive || Fail("exited child requires explicit stop recovery before restart", error);
  }
  if (child_.pid != -1) return Fail("unresolved child prevents another launch", error);
  if (!native::LaunchProcessDescriptor(executable_, arguments_, timeout_, &child_, error, clock_jail_)) {
    failed_start_ = true;
    return false;
  }
  return true;
}
}  // namespace dang::ntp
