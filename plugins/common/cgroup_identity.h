// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Retained cgroup-v2 directory and reader-namespace identity. */
#pragma once
#include <memory>
#include <string>
namespace dang::native {
/** Own kernel references, not merely a cgroup pathname. Verify refuses a
 * changed reader cgroup namespace, cgroup filesystem root, missing path or
 * recreated directory. Destruction closes descriptors only, never removes a
 * cgroup or migrates/stops a process. Calls/destruction are serialized.
 * Initial manager/reader view provenance is trusted caller policy; this does
 * not establish process membership, continuous migration fencing or exclusivity.
 */
class CgroupIdentity {
 public:
  CgroupIdentity() = default;
  CgroupIdentity(const CgroupIdentity&) = delete;
  CgroupIdentity& operator=(const CgroupIdentity&) = delete;
  virtual ~CgroupIdentity() = default;
  virtual bool Verify(std::string* error) = 0;
};
/** Read-only capture under genuine cgroup-v2 /sys/fs/cgroup, walking only
 * canonical non-root path components without following symlinks. Retain root,
 * leaf and reader cgroup namespace handles. Unsupported/unavailable metadata
 * fails closed without echoing paths. No helper command or filesystem write.
 */
std::unique_ptr<CgroupIdentity> PinLinuxUnifiedCgroup(const std::string& path,
                                                   std::string* error);
}
