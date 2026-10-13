// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Private test bootstrap across dlopen without exporting C++ objects.
 * Never included by dangd or the ordinary NTP module. The live harness validates
 * and confines resources before supplying this retained service to the fixture.
 * Callbacks are serialized; error strings remain valid until the next call.
 */
#pragma once
struct NtpNativeOwnerFixtureV1 {
  const char* configuration;
  const char* native_prefix;
  void* owner;
  void (*retain)(void*);
  void (*release)(void*);
  int (*active)(void*, int*, const char**);
  int (*set_active)(void*, int, const char**);
};
using NtpRegisterNativeOwnerFixture = int (*)(const NtpNativeOwnerFixtureV1*);
/** Test policy bootstrap: module constructs the native lifecycle itself.
 * Only confinement/probe storage crosses as a retained opaque C cookie.
 */
struct NtpOwnedBootstrapFixtureV1 {
  const char* directory;
  const char* native_prefix;
  int clock_jail;
  void* owner;
  void (*retain)(void*);
  void (*release)(void*);
  int (*probe)(void*, int timeout_ms, unsigned* leap, unsigned* stratum,
               int* synchronized, const char** error);
};
using NtpRegisterOwnedBootstrapFixture = int (*)(const NtpOwnedBootstrapFixtureV1*);
