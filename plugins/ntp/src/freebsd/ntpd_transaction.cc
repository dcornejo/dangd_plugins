// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Stop/install/activate ordering and retryable base-ntpd compensation. */
#include "plugins/ntp/src/freebsd/ntpd_transaction.h"
#include <optional>
#include <string_view>
namespace dang::ntp {
namespace {
bool Fail(const char* message, std::string* error) {
  if (error) *error = message;
  return false;
}
}  // namespace
bool NtpdTransaction::Capture(const std::string& path, std::string* error) {
  if (state_ != State::kNew)
    return Fail("ntpd transaction may only be captured once", error);
  state_ = State::kInvalid;
  if (!service_.Active(&initially_active_, error) || !file_.Capture(path, error))
    return false;
  state_ = State::kCaptured;
  return true;
}
bool NtpdTransaction::Apply(const std::string& fragment, std::string* error) {
  if (state_ != State::kCaptured)
    return Fail("ntpd transaction is not ready to apply", error);
  if (!Stop(error) || !Install(fragment, error)) return false;
  return fragment.empty() || Activate(error);
}
bool NtpdTransaction::Stop(std::string* error) {
  if (state_ != State::kCaptured)
    return Fail("ntpd transaction is not ready to stop", error);
  std::string failure;
  if (!service_.SetActive(false, &failure)) return Abort(failure, error);
  state_ = State::kStopped;
  return true;
}
bool NtpdTransaction::Install(const std::string& fragment, std::string* error) {
  if (state_ != State::kStopped)
    return Fail("ntpd installation requires an acknowledged stop", error);
  std::string failure;
  file_attempted_ = true;
  const auto image = fragment.empty() ? std::nullopt :
      std::optional<std::string_view>(fragment);
  if (!file_.Install(image, 0644, &failure)) return Abort(failure, error);
  state_ = fragment.empty() ? State::kApplied : State::kInstalled;
  return true;
}
bool NtpdTransaction::Activate(std::string* error) {
  if (state_ != State::kInstalled)
    return Fail("ntpd activation requires installed configuration", error);
  std::string failure;
  if (!service_.SetActive(true, &failure)) return Abort(failure, error);
  state_ = State::kApplied;
  return true;
}
bool NtpdTransaction::Abort(const std::string& failure, std::string* error) {
  std::string compensation;
  const bool restored = Compensate(&compensation);
  if (error) {
    *error = failure;
    if (!restored) *error += "; ntpd compensation failed: " + compensation;
  }
  return false;
}
bool NtpdTransaction::Compensate(std::string* error) {
  state_ = State::kRecoveryPending;
  // A failing native call is not proof of unchanged state. Stop again before
  // restoring files, and never activate against an unacknowledged restoration.
  if (!service_.SetActive(false, error)) return false;
  if (file_attempted_ && !file_.Rollback(error)) return false;
  if (initially_active_ && !service_.SetActive(true, error)) return false;
  state_ = State::kRestored;
  return true;
}
bool NtpdTransaction::Rollback(std::string* error) {
  if (state_ == State::kRestored) return true;
  if (state_ != State::kApplied && state_ != State::kRecoveryPending &&
      state_ != State::kStopped && state_ != State::kInstalled)
    return Fail("ntpd transaction has no applied checkpoint", error);
  return Compensate(error);
}
}  // namespace dang::ntp
