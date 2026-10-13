// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Loaded standard ABI callbacks retain injected recovery authority.
 * No C++ owner crosses dlopen: the separate fixture builds it internally.
 */
#include <dlfcn.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include <limits>
#include <unistd.h>
#include "dangd/plugin_api.h"
#include "ntp_native_owner_fixture.h"
int main(int argc, char** argv) {
  if (argc == 3 && std::string(argv[2]) == "--bad-native-policy") {
    // Even a valid fake-mode path must not rescue a requested native bootstrap.
    // An impossible jail/dedicated-root policy fails before fork or probe on
    // every platform. Count retained-cookie releases as well as refusal.
    setenv("DANG_NTP_OWNER_FIXTURE_FILE", "/tmp/dang-owner-must-not-fallback", 1);
    void* module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL); if (!module) return 1;
    auto register_owned = reinterpret_cast<NtpRegisterOwnedBootstrapFixture>(dlsym(module, "dang_ntp_fixture_register_owned"));
    auto initialize = reinterpret_cast<DangPluginInitV10>(dlsym(module, "dang_plugin_init_v10"));
    struct Cookie { unsigned references = 1, probes = 0; };
    auto* cookie = new Cookie;
    auto retain = [](void* value) { ++static_cast<Cookie*>(value)->references; };
    auto release = [](void* value) {
      auto* current = static_cast<Cookie*>(value);
      if (--current->references == 0) delete current;
    };
    NtpOwnedBootstrapFixtureV1 input{"/", "", std::numeric_limits<int>::max(),
        cookie, retain, release,
        [](void* value, int, unsigned*, unsigned*, int*, const char**) -> int {
          ++static_cast<Cookie*>(value)->probes; return 0;
        }};
    const bool refused = register_owned && initialize && register_owned(&input) &&
        !initialize() && cookie->references == 1 && cookie->probes == 0;
    dlclose(module); release(cookie); unsetenv("DANG_NTP_OWNER_FIXTURE_FILE");
    return refused ? 0 : 1;
  }
  if (argc == 3 && std::string(argv[2]) == "--missing-owner") {
    // A failed test bootstrap must refuse initialization, not silently select
    // an ordinary adapter. Each CTest run has its own module/process lifetime.
    unsetenv("DANG_NTP_OWNER_FIXTURE_FILE");
    void* module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL); if (!module) return 1;
    auto initialize = reinterpret_cast<DangPluginInitV10>(dlsym(module, "dang_plugin_init_v10"));
    const bool refused = initialize && !initialize();
    dlclose(module); return refused ? 0 : 1;
  }
  if (argc != 2) return 2;
  char pattern[] = "/tmp/dang-ntp-loaded-owner-XXXXXX";
  const char* root = mkdtemp(pattern); if (!root) return 1;
  struct Files {
    std::string root;
    ~Files() { std::error_code ignored; std::filesystem::remove_all(root, ignored); }
  } files{root};  // Recoverable test artifacts do not accumulate after failure.
  const std::string file = std::string(root) + "/managed.conf";
  std::ofstream(file) << "original";
  setenv("DANG_NTP_OWNER_FIXTURE_FILE", file.c_str(), 1);
  void* library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!library) { std::cerr << dlerror() << '\n'; return 1; }
  auto init = reinterpret_cast<DangPluginInitV10>(dlsym(library, "dang_plugin_init_v10"));
  const auto* table = init ? init() : nullptr; if (!table) return 1;
  const auto& base = table->v9.v8.v7.v6.v5.v4.v3.v2.v1;
  const auto& hw = table->v9.v8.v7.v6.v5.v4;
  auto calls = reinterpret_cast<unsigned(*)()>(dlsym(library, "dang_ntp_fixture_calls"));
  auto pending = reinterpret_cast<int(*)()>(dlsym(library, "dang_ntp_fixture_pending"));
  auto recover = reinterpret_cast<int(*)()>(dlsym(library, "dang_ntp_fixture_recover"));
  auto shutdown = reinterpret_cast<int(*)()>(dlsym(library, "dang_ntp_fixture_shutdown"));
  auto refuse = reinterpret_cast<void(*)(int)>(dlsym(library, "dang_ntp_fixture_refuse_stop"));
  if (!calls || !pending || !recover || !shutdown || !refuse || !base.context) return 1;
  const std::string before = "<config><ntp xmlns=\"urn:ietf:params:xml:ns:yang:ietf-ntp\"/></config>";
  const std::string proposed = "<config><ntp xmlns=\"urn:ietf:params:xml:ns:yang:ietf-ntp\"><unicast-configuration><address>127.0.0.2</address><type>uc-server</type></unicast-configuration></ntp></config>";
  auto read = [&] { std::ifstream in(file); return std::string(std::istreambuf_iterator<char>(in), {}); };
  DangPluginErrorV1 error{};
  auto require = [&](bool ok) {
    if (!ok) std::cerr << (error.message ? error.message : "loaded owner assertion failed") << '\n';
    return ok;
  };
  std::string accepted;
  // Commit first; then fail undo of a reverse proposal. All transaction work
  // uses the normal table, with fixture exports only for failure/recovery control.
  for (bool accept : {true, false}) {
    DangTransactionV1 txn{accept ? before.c_str() : proposed.c_str(),
                          accept ? proposed.c_str() : before.c_str(), "[]"};
    void* prepared = nullptr;
    if (!require(base.prepare(base.context, &txn, &prepared, &error)) ||
        !require(base.validate(base.context, prepared, &error))) return 1;
    void* competing = nullptr;
    if (base.prepare(base.context, &txn, &competing, &error) || competing) return 1;
    std::vector<std::string> ids;
    for (std::size_t i = 0; i < hw.hardware_action_count(base.context, prepared); ++i) {
      DangHardwareActionV1 action{};
      if (!require(hw.hardware_action_at(base.context, prepared, i, &action, &error))) return 1;
      ids.emplace_back(action.action_id);
      if (!require(hw.apply_hardware_action(base.context, prepared, ids.back().c_str(), &error))) return 1;
    }
    if (ids.empty()) return 1;
    if (!accept) {
      refuse(1);
      if (hw.rollback_hardware_action(base.context, prepared, ids.back().c_str(), &error)) return 1;
    }
    const auto count = calls(); const auto image = read();
    const auto decision = accept ? DANG_PREPARED_ACCEPTED_V1 : DANG_PREPARED_RECOVERY_REQUIRED_V1;
    if (!require(table->prepared_outcome(base.context, prepared, decision, &error)) ||
        !require(table->prepared_outcome(base.context, prepared, decision, &error)) ||
        table->prepared_outcome(base.context, prepared, DANG_PREPARED_ABORTED_V1, &error)) return 1;
    base.release(base.context, prepared);
    if (calls() != count || read() != image) return 1;
    if (accept) { accepted = image; if (pending()) return 1; }
    else {
      if (!pending() || shutdown() || recover() ||
          base.prepare(base.context, &txn, &competing, &error)) return 1;
      refuse(0);
      if (!recover() || pending() || read() != accepted) return 1;
    }
  }
  if (!shutdown()) return 1;
  dlclose(library); unsetenv("DANG_NTP_OWNER_FIXTURE_FILE");
  std::cout << "PASS: loaded v10 owner acceptance/release, failed undo, retained recovery and explicit retry\n";
  return 0;
}
