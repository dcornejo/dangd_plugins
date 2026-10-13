// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file No implicit takeover or compensation on stale activation authority. */
#include "plugins/ntp/src/authority_time_service.h"
#include <utility>
namespace dang::ntp {
namespace {
bool Fail(const char* message, std::string* error) {
  if (error) *error = message;
  return false;
}
}
AuthorityTimeService::AuthorityTimeService(std::unique_ptr<TimeService> service, Check check)
    : service_(std::move(service)), check_(std::move(check)) {}
bool AuthorityTimeService::CheckAuthority(std::string* error) {
  if (!check_) return Fail("missing time-service activation authority check", error);
  if (check_(error)) return true;
  if (error && error->empty()) *error = "time-service activation authority refused";
  return false;
}
bool AuthorityTimeService::Active(bool* active, std::string* error) {
  if (error) error->clear();
  if (!active) return Fail("missing time-service activity output", error);
  *active = false;
  if (!service_) return Fail("missing authority-guarded time service", error);
  return service_->Active(active, error);
}
bool AuthorityTimeService::SetActive(bool active, std::string* error) {
  if (error) error->clear();
  if (!service_) return Fail("missing authority-guarded time service", error);
  if (!active) return service_->SetActive(false, error);
  return CheckAuthority(error) && service_->SetActive(true, error) && CheckAuthority(error);
}
}
