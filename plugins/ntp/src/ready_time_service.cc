// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Keep lifecycle failures and readiness failures compensatable. */
#include "plugins/ntp/src/ready_time_service.h"
#include <utility>

namespace dang::ntp {
namespace {
bool Fail(const char* message, std::string* error) {
  if (error) *error = message;
  return false;
}
}  // namespace
ReadyTimeService::ReadyTimeService(TimeService& lifecycle, std::string address,
    std::uint16_t port, std::chrono::milliseconds timeout, Probe probe)
    : lifecycle_(lifecycle), address_(std::move(address)), port_(port),
      timeout_(timeout), probe_(std::move(probe)) {}
bool ReadyTimeService::Valid(std::string* error) const {
  if ((address_ != "127.0.0.1" && address_ != "::1") || port_ == 0 ||
      timeout_.count() < 1 || timeout_.count() > 30000 || !probe_)
    return Fail("invalid time-service readiness policy", error);
  return true;
}
bool ReadyTimeService::Active(bool* active, std::string* error) {
  if (error) error->clear();
  if (!active) return Fail("missing time-service activity output", error);
  *active = false;
  if (!Valid(error)) return false;
  return lifecycle_.Active(active, error);
}
bool ReadyTimeService::SetActive(bool active, std::string* error) {
  if (error) error->clear();
  if (!Valid(error) || !lifecycle_.SetActive(active, error)) return false;
  bool observed = false;
  if (!lifecycle_.Active(&observed, error)) return false;
  if (observed != active)
    return Fail("time-service state does not match requested activity", error);
  if (!active) return true;
  NtpReadiness response;
  if (!probe_(address_, port_, timeout_, &response, error)) return false;
  // A valid unsynchronized reply is readiness, not a reason to restart a daemon.
  // Re-observe the owned lifecycle so a response followed by known process exit
  // is never acknowledged as a successful activation.
  if (!lifecycle_.Active(&observed, error)) return false;
  if (!observed) return Fail("time service exited during readiness", error);
  return true;
}
}  // namespace dang::ntp
