// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Retained read-only authority checks around explicit service activation. */
#pragma once
#include <functional>
#include <memory>
#include "plugins/ntp/src/time_service.h"
namespace dang::ntp {
/** Own a lifecycle/readiness composition without implicitly operating it.
 * Each SetActive(true), even for an already active service, requires authority
 * before delegation and again after successful activation/readiness. The check
 * must be read-only, bounded by caller policy, and retain its dependencies. It
 * must not grant authority by stopping competitors, repair paths or change a
 * clock. A missing check refuses activation; no cached success is used.
 *
 * Failed post-check can leave the service live. Never stop, retry or relaunch
 * automatically: transaction compensation remains explicit and may itself be
 * pending if restoring activity requires authority which has been revoked.
 * Active() and SetActive(false) bypass admission so exact owned-child observation
 * and cleanup remain available after authority loss. The wrapped lifecycle still
 * validates that authority; bypassing admission is not arbitrary process access.
 *
 * These are boundary observations, NOT continuous OS-service fencing, endpoint
 * reservation, crash recovery or rollback of already applied clock corrections.
 * Destructor only releases storage; it never stops a service or calls the check.
 * Callers serialize operations and keep captured dependencies alive; exceptions
 * follow the surrounding plugin's exception boundary and are not retried here.
 */
class AuthorityTimeService final : public TimeService {
 public:
  using Check = std::function<bool(std::string*)>;
  AuthorityTimeService(std::unique_ptr<TimeService> service, Check check);
  bool Active(bool* active, std::string* error) override;
  bool SetActive(bool active, std::string* error) override;
 private:
  bool CheckAuthority(std::string* error);
  std::unique_ptr<TimeService> service_;
  Check check_;
};
}
