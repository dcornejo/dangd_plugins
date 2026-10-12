// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_NTP_FREEBSD_NTPD_CONFIG_H_
#define DANG_PLUGINS_NTP_FREEBSD_NTPD_CONFIG_H_
#include <string>
#include "plugins/ntp/src/ntp_config.h"
namespace dang::ntp {
/**
 * Render the conservative base-ntpd unicast subset without host side effects.
 *
 * Preserve server/peer, NTPv3/v4, polling and server burst/iburst exactly.
 * Reject custom ports, per-association interface binding, authentication,
 * reference-clock and ACL intent until their exact native semantics are
 * implemented. Never map auth-enabled to ntpd's enable/disable auth flag:
 * that flag controls dynamic associations, not packet authentication itself.
 * The output is cleared on failure or absent /ntp. No file is installed and
 * no service is started; lifecycle/ownership checks remain separate work.
 */
[[nodiscard]] bool RenderNtpdConfig(const Config& config, std::string* fragment,
                                   std::string* error, std::string* error_path);
}  // namespace dang::ntp
#endif
