// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Assemble pinned native authority before any transaction can launch. */
#include "plugins/ntp/src/freebsd/ntpd_owned.h"
#include "plugins/ntp/src/freebsd/ntpd_deployment.h"
#include "plugins/ntp/src/process_time_service.h"
#include "plugins/common/clock_agents.h"
#include "plugins/common/resource_lease.h"
#include <unistd.h>
#if defined(__FreeBSD__)
#include <sys/types.h>
#include <sys/sysctl.h>
#endif
namespace dang::ntp {
namespace {
/** Revalidate held cooperative authority before activation. Cleanup of the
 * exact owned child remains possible after path loss; never reacquire silently.
 */
class LeaseGuard final : public TimeService {
 public:
  LeaseGuard(TimeService& lifecycle, std::shared_ptr<native::ResourceLease> lease)
      : lifecycle_(lifecycle), lease_(std::move(lease)) {}
  bool Active(bool* active, std::string* error) override { return lifecycle_.Active(active, error); }
  bool SetActive(bool active, std::string* error) override {
    return (!active || lease_->Verify(error)) && lifecycle_.SetActive(active, error);
  }
 private:
  TimeService& lifecycle_;
  std::shared_ptr<native::ResourceLease> lease_;
};
struct Resources {
  // Reverse destruction: lifecycle before deployment fds/child storage, then
  // caller's confinement/probe bundle. No destructor stops/reaps a live daemon.
  std::shared_ptr<void> confinement;
  std::shared_ptr<native::ResourceLease> host_lease;
  NtpdDeployment deployment;
  native::LaunchedProcess child;
  std::unique_ptr<ProcessTimeService> lifecycle;
  std::unique_ptr<LeaseGuard> guarded_lifecycle;
};
}
std::shared_ptr<NtpdDeploymentContext> CreateOwnedNtpdContext(
    NtpdOwnedPolicy policy, std::string* error) {
  if (error) error->clear();
  auto fail = [&](const char* text) -> std::shared_ptr<NtpdDeploymentContext> {
    if (error) *error = text;
    return nullptr;
  };
  if (!ValidateNtpdOwnedPolicy(policy, error)) return nullptr;
  auto resources = std::make_shared<Resources>();
  if (policy.clock_policy == NtpdClockPolicy::kHostClockDiscipline) {
#if defined(__FreeBSD__)
    if (geteuid() != 0) return fail("host clock discipline requires root-owned bootstrap");
    int jailed = -1; std::size_t length = sizeof(jailed);
    if (sysctlbyname("security.jail.jailed", &jailed, &length, nullptr, 0) != 0 || jailed != 0)
      return fail("host clock discipline requires an unjailed bootstrap");
    if (!policy.admit_host_clock(error)) {
      if (error && error->empty()) *error = "host clock authority admission refused";
      return nullptr;
    }
    if (!native::CheckHostClockAgents(error)) return nullptr;
    resources->host_lease = native::AcquireResourceLease(
        "/var/run/dangd", "host-clock.lock", 0, false, error);
    if (!resources->host_lease) return nullptr;
#else
    return fail("native ntpd host clock bootstrap requires FreeBSD");
#endif
  } else if (!native::ValidateClockDeniedJail(policy.clock_jail, error)) return nullptr;
  resources->confinement = std::move(policy.confinement_owner);
  if (!PrepareNtpdDeployment("/usr/sbin/ntpd", policy.directory, 0,
      policy.allow_temporary_ancestors, &resources->deployment, error)) return nullptr;
  resources->lifecycle = std::make_unique<ProcessTimeService>(
      resources->deployment.executable, resources->deployment.arguments,
      resources->child, policy.process_timeout, policy.clock_jail);
  TimeService* lifecycle = resources->lifecycle.get();
  if (resources->host_lease) {
    resources->guarded_lifecycle = std::make_unique<LeaseGuard>(*lifecycle, resources->host_lease);
    lifecycle = resources->guarded_lifecycle.get();
  }
  auto ready = std::make_unique<ReadyTimeService>(*lifecycle,
      "127.0.0.1", 123, policy.readiness_timeout, std::move(policy.probe));
  return std::make_shared<NtpdDeploymentContext>(std::move(ready),
      resources->deployment.configuration, std::move(policy.native_prefix), resources);
}
}
