// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Native advisory authority retained across prepared/recovery lifetimes. */
#pragma once
#include <memory>
#include <string>
#include <sys/types.h>
namespace dang::native {
class ResourceLease;
/** Acquire a nonblocking exclusive advisory lease on an existing private empty
 * regular file in a trusted directory. Never creates/writes/unlinks a file or
 * starts/stops a service. No symlinks, hardlinks, special/group/other permissions.
 * Production uses root ownership and disallows temporary ancestors. The explicit
 * exception/owner parameters allow disposable tests, not host admission bypass.
 */
std::shared_ptr<ResourceLease> AcquireResourceLease(const std::string& directory,
    const std::string& name, uid_t owner, bool temporary, std::string* error);
/** Descriptor-owned cooperative lease; final release closes descriptors only.
 * Keeps the lease until its last strong owner dies, including retained recovery.
 * It is not a fence against noncooperating agents, another mount/namespace or
 * privileged replacement. All actors must agree on the same local trusted file.
 * Caller serializes verification and must retain this object while authority is
 * unresolved. Path identity is checked without relinquishing the held lock.
 */
class ResourceLease {
 public:
  ~ResourceLease();
  ResourceLease(const ResourceLease&) = delete;
  ResourceLease& operator=(const ResourceLease&) = delete;
  /** Recheck private file and directory identity; never repair/reacquire. */
  bool Verify(std::string* error) const;
 private:
  friend std::shared_ptr<ResourceLease> AcquireResourceLease(
      const std::string&, const std::string&, uid_t, bool, std::string*);
  ResourceLease(int directory_fd, int file_fd, std::string directory,
      std::string name, uid_t owner, bool temporary);
  int directory_fd_, file_fd_;
  std::string directory_, name_;
  uid_t owner_;
  bool temporary_;
};
}
