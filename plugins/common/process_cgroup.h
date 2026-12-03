// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Bounded exact Linux cgroup-v2 membership policy, without native I/O. */
#pragma once
#include <string>
#include <string_view>
namespace dang::native {
/** Conservative non-root absolute cgroup path. No traversal, empty components,
 * escapes or whitespace. This is a supported policy subset, not normalization
 * of every possible kernel/systemd name. Never infer membership by prefix.
 */
inline bool ValidUnifiedCgroupPath(std::string_view path) {
  if (path.size() < 2 || path.size() > 4096 || path.front() != '/' || path.back() == '/') return false;
  for (std::size_t offset = 1; offset < path.size();) {
    const auto end = path.find('/', offset);
    const auto part = path.substr(offset, end == std::string_view::npos ? end : end - offset);
    if (part.empty() || part == "." || part == "..") return false;
    for (const char c : part)
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' || c == '@' || c == ':')) return false;
    if (end == std::string_view::npos) break;
    offset = end + 1;
  }
  return true;
}
/** Validate one bounded proc cgroup snapshot against a trusted exact path.
 * Accept only one unified 0:: record, with at most one terminal LF; v1/hybrid,
 * duplicates, malformed/noncanonical paths and root membership fail closed.
 * No native reads, account resolution, process creation or cgroup writes.
 * Caller establishes snapshot provenance and a compatible manager/reader cgroup
 * namespace view. Equality is a snapshot, not a retained cgroup identity, fence
 * against migration/path recreation or proof of exclusive process ownership.
 * Diagnostics never echo snapshot contents or expected paths.
 */
[[nodiscard]] bool ValidateLinuxUnifiedCgroup(std::string_view snapshot,
    std::string_view expected, std::string* error);
}
