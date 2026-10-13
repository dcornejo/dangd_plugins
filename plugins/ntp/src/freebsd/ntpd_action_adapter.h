// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Ordered plugin actions over the tested base-ntpd transaction. */
#pragma once
#include "plugins/ntp/src/ntp_adapter.h"
#include "plugins/ntp/src/time_service.h"
namespace dang::ntp {
/** Compose ordered NativeAdapter actions with an explicitly owned lifecycle.
 * The caller validates deployment/path and supplies service lifetime/identity.
 * Null service returns nullptr. The optional fixed native prefix is trusted
 * deployment policy (used by isolated tests), never supplied by model XML; its
 * syntax/trust is caller policy, not part of RenderNtpdConfig validation.
 * Actions freeze rendered before/proposed images and the complete action plan,
 * use one shared before-image, and bind each checkpoint to its exact address.
 * Caller keeps checkpoint addresses stable until this adapter is released.
 * Reverse rollback is idempotent per bound checkpoint and supports partial
 * failure/retry. Destruction never rolls back, stops or destroys a host daemon;
 * the supplied service must retain its process authority outside this adapter
 * if recovery or activity survives transaction release.
 * This does not enable platform-factory selection, operational publication,
 * persistent daemon ownership, durable recovery or production installation.
 */
std::unique_ptr<NativeAdapter> CreateNtpdActionAdapter(
    AdapterDescriptor descriptor, std::unique_ptr<TimeService> service,
    std::string configuration_path, std::string native_prefix = {});
}  // namespace dang::ntp
