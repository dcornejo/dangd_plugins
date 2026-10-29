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
class OwnedReady final : public TimeService {
 public:
  OwnedReady(std::unique_ptr<TimeService> lifecycle, TimeReadinessPolicy policy,
      ReadyTimeService::Probe probe)
      : lifecycle_(std::move(lifecycle)), ready_(*lifecycle_, std::move(policy.address),
          policy.port, policy.timeout, std::move(probe)) {}
  bool Active(bool* active, std::string* error) override { return ready_.Active(active, error); }
  bool SetActive(bool active, std::string* error) override { return ready_.SetActive(active, error); }
 private:
  // Reverse destruction releases the borrowing decorator before its lifecycle.
  std::unique_ptr<TimeService> lifecycle_;
  ReadyTimeService ready_;
};
}  // namespace
bool ValidateTimeReadinessPolicy(const TimeReadinessPolicy& policy, std::string* error) {
  if (error) error->clear();
  if ((policy.address != "127.0.0.1" && policy.address != "::1") || policy.port == 0 ||
      policy.timeout.count() < 1 || policy.timeout.count() > 30000)
    return Fail("invalid time-service readiness policy", error);
  return true;
}
ReadyTimeService::ReadyTimeService(TimeService& lifecycle, std::string address,
    std::uint16_t port, std::chrono::milliseconds timeout, Probe probe)
    : lifecycle_(lifecycle), address_(std::move(address)), port_(port),
      timeout_(timeout), probe_(std::move(probe)) {}
bool ReadyTimeService::Valid(std::string* error) const {
  return ValidateTimeReadinessPolicy({address_, port_, timeout_}, error) &&
      (probe_ || Fail("missing time-service readiness probe", error));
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
std::unique_ptr<TimeService> CreateReadyTimeService(std::unique_ptr<TimeService> lifecycle,
    TimeReadinessPolicy policy, ReadyTimeService::Probe probe, std::string* error) {
  if (!ValidateTimeReadinessPolicy(policy, error)) return nullptr;
  if (!lifecycle || !probe) {
    Fail("owned readiness requires lifecycle and probe", error); return nullptr;
  }
  return std::make_unique<OwnedReady>(std::move(lifecycle), std::move(policy), std::move(probe));
}
}  // namespace dang::ntp
