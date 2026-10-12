// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_NTP_TIME_SERVICE_H_
#define DANG_PLUGINS_NTP_TIME_SERVICE_H_
#include <string>
namespace dang::ntp {
/**
 * Shared observed-state lifecycle contract for chrony and base ntpd.
 *
 * Success means the requested state was observed after bounded completion,
 * not merely that a request was enqueued. Failure may have changed state;
 * callers must compensate explicitly. Active rejects transitional/unknown
 * states rather than guessing inactive. Implementations provide diagnostics
 * and must use native APIs when available, never shell command construction.
 * This interface does not itself select or trust a host daemon; each native
 * implementation must verify ownership, invocation and process identity.
 */
class TimeService {
 public:
  virtual ~TimeService() = default;
  virtual bool Active(bool* active, std::string* error) = 0;
  virtual bool SetActive(bool active, std::string* error) = 0;
};
}  // namespace dang::ntp
#endif
