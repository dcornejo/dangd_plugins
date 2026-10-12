// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
#ifndef DANG_PLUGINS_NTP_CHRONY_PREFLIGHT_H_
#define DANG_PLUGINS_NTP_CHRONY_PREFLIGHT_H_
#include <string>
#include <string_view>
namespace dang::ntp {
/**
 * Validate a dedicated wrapper's ownership boundary before service mutation.
 * Require one literal managed include; reject alternate includes, source
 * directories, unmanaged sources/keys/listeners/local clocks and unknown
 * directives. Infrastructure directives have no modeled source semantics.
 * Disposable tests may additionally bind/allow only IPv4 loopback; their
 * pidfile, driftfile, logdir and command socket must be the fixed chronyd.pid,
 * chronyd.drift, logs and chronyd.sock children of the managed-fragment
 * directory. Repeated infrastructure directives are rejected in every mode.
 * This is lexical containment, not a lock against privileged symlink or file
 * substitution; native deployment ownership checks remain necessary. This text
 * check does not prove the service's ExecStart selects the wrapper; native
 * command-line, directory ownership and readback checks remain required.
 */
bool ValidateChronyWrapper(std::string_view text, std::string_view fragment,
                           bool isolated_test, std::string* error);
}  // namespace dang::ntp
#endif
