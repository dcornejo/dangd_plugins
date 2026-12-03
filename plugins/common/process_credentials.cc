// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Strict credential grammar shared by native process inspectors. */
#include "plugins/common/process_credentials.h"
#include <algorithm>
#include <charconv>
namespace dang::native {
namespace {
constexpr std::size_t group_limit = 4096;
bool Fail(const char* text, std::string* error) { if (error) *error = text; return false; }
bool UniqueSorted(const std::vector<std::uint32_t>& values) {
  return std::is_sorted(values.begin(), values.end()) &&
      std::adjacent_find(values.begin(), values.end()) == values.end();
}
bool Numbers(std::string_view text, std::size_t limit, std::vector<std::uint32_t>* values) {
  while (!text.empty()) {
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) break;
    text.remove_prefix(first);
    const auto end = text.find_first_of(" \t");
    const auto token = text.substr(0, end);
    std::uint32_t value = 0;
    const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
    if (values->size() == limit || parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size())
      return false;
    values->push_back(value);
    if (end == std::string_view::npos) break;
    text.remove_prefix(end);
  }
  return true;
}
}
bool ValidateLinuxProcCredentials(std::string_view status,
    const ProcessCredentialPolicy& policy, std::string* error) {
  if (error) error->clear();
  if (policy.supplementary_groups.size() > group_limit || !UniqueSorted(policy.supplementary_groups))
    return Fail("invalid expected process credential policy", error);
  if (status.empty() || status.size() > 65536 || status.find('\0') != std::string_view::npos)
    return Fail("invalid process credential snapshot", error);
  bool uid_seen = false, gid_seen = false, groups_seen = false;
  while (!status.empty()) {
    const auto end = status.find('\n');
    const auto line = status.substr(0, end);
    const bool uid = line.starts_with("Uid:"), gid = line.starts_with("Gid:"), groups = line.starts_with("Groups:");
    if (uid || gid || groups) {
      bool& seen = uid ? uid_seen : (gid ? gid_seen : groups_seen);
      if (seen) return Fail("duplicate process credential record", error);
      seen = true;
      std::vector<std::uint32_t> values;
      if (!Numbers(line.substr(groups ? 7 : 4), groups ? group_limit : 4, &values))
        return Fail("malformed process credential record", error);
      if (groups) {
        std::sort(values.begin(), values.end());
        if (!UniqueSorted(values) || values != policy.supplementary_groups)
          return Fail("unexpected process supplementary groups", error);
      } else if (values.size() != 4 || !std::all_of(values.begin(), values.end(),
                     [&](std::uint32_t value) { return value == (uid ? policy.uid : policy.gid); }))
        return Fail("unexpected process user or group credentials", error);
    }
    if (end == std::string_view::npos) break;
    status.remove_prefix(end + 1);
  }
  return (uid_seen && gid_seen && groups_seen) || Fail("missing process credential records", error);
}
}
