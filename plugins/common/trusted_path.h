// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Descriptor-based path ownership checks for dedicated deployments. */
#pragma once
#include <sys/types.h>
#include <string>
namespace dang::native {
/** Open an absolute normalized directory through nonsymbolic components.
 * Ancestors belong to root or owner and are not group/other writable. When
 * explicitly allowed, sticky root-owned /tmp, /var/tmp or /private/tmp may be
 * ancestors, never the dedicated leaf. The leaf must belong to owner. Returns
 * a caller-owned CLOEXEC descriptor or -1. No filesystem mutation occurs.
 * This is not a lock against subsequent changes by root/the trusted owner.
 */
int OpenTrustedDirectory(const std::string& path, uid_t owner,
                         bool allow_temporary_ancestors, std::string* error);
/** Open and retain a readable regular executable through trusted ancestors.
 * No symlinks, multiple links, special mode bits or group/other writes. The
 * executable belongs to owner and has owner execute permission. Returns an
 * owned CLOEXEC fd or -1. This is filesystem trust, not a daemon allowlist,
 * executable format validation or privilege confinement.
 */
int OpenTrustedExecutable(const std::string& path, uid_t owner,
                          bool allow_temporary_ancestors, std::string* error);
}  // namespace dang::native
