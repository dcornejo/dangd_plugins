// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Assemble pinned native authority before any transaction can launch. */
#include "plugins/ntp/src/freebsd/ntpd_owned.h"
#include "plugins/ntp/src/freebsd/ntpd_deployment.h"
#include "plugins/ntp/src/process_time_service.h"
namespace dang::ntp {
namespace {
struct Resources {
  // Reverse destruction: lifecycle before deployment fds/child storage, then
  // caller's confinement/probe bundle. No destructor stops/reaps a live daemon.
  std::shared_ptr<void> confinement;
  NtpdDeployment deployment;
  native::LaunchedProcess child;
  std::unique_ptr<ProcessTimeService> lifecycle;
};
}
std::shared_ptr<NtpdDeploymentContext> CreateOwnedNtpdContext(
    NtpdOwnedPolicy policy, std::string* error) {
  if (error) error->clear();
  auto fail = [&](const char* text) -> std::shared_ptr<NtpdDeploymentContext> {
    if (error) *error = text;
    return nullptr;
  };
  if (!policy.confinement_owner || !policy.probe || policy.process_timeout.count() < 1 ||
      policy.process_timeout.count() > 30000 || policy.readiness_timeout.count() < 1 ||
      policy.readiness_timeout.count() > 30000)
    return fail("ntpd owner requires confinement/probe lifetime and bounded timeouts");
  if (!native::ValidateClockDeniedJail(policy.clock_jail, error)) return nullptr;
  auto resources = std::make_shared<Resources>();
  resources->confinement = std::move(policy.confinement_owner);
  if (!PrepareNtpdDeployment("/usr/sbin/ntpd", policy.directory, 0,
      policy.allow_temporary_ancestors, &resources->deployment, error)) return nullptr;
  resources->lifecycle = std::make_unique<ProcessTimeService>(
      resources->deployment.executable, resources->deployment.arguments,
      resources->child, policy.process_timeout, policy.clock_jail);
  auto ready = std::make_unique<ReadyTimeService>(*resources->lifecycle,
      "127.0.0.1", 123, policy.readiness_timeout, std::move(policy.probe));
  return std::make_shared<NtpdDeploymentContext>(std::move(ready),
      resources->deployment.configuration, std::move(policy.native_prefix), resources);
}
}
