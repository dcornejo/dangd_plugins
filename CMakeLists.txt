# Copyright 2026 David Cornejo
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.24)
project(dang_plugins VERSION 0.1.0 LANGUAGES CXX)

option(DANG_RIB_NATIVE_TESTS
  "Run privileged RFC 8431 tests in disposable network isolation" OFF)
option(DANG_FRR_NATIVE_TESTS
  "Run privileged FRR tests against a disposable mgmtd pathspace" OFF)
option(DANG_SYSTEM_NATIVE_TESTS
  "Run privileged RFC 7317 service-manager tests against chrony" OFF)

include(CTest)
find_package(LibXml2 REQUIRED)
find_package(nlohmann_json 3.11 REQUIRED)
find_package(pugixml REQUIRED)
find_package(Threads REQUIRED)

add_executable(frr-schema-inventory
  plugins/frr/src/schema_inventory.cc
  plugins/frr/src/schema_inventory_probe.cc)
target_compile_features(frr-schema-inventory PRIVATE cxx_std_20)
target_include_directories(frr-schema-inventory PRIVATE plugins/frr/src)
target_link_libraries(frr-schema-inventory PRIVATE LibXml2::LibXml2)
target_compile_options(frr-schema-inventory PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

add_executable(frr-mgmtd-session-check
  plugins/frr/src/mgmtd_session_probe.cc
  plugins/frr/src/mgmtd_session.cc
  plugins/frr/src/mgmtd_transport.cc
  plugins/frr/src/mgmtd_wire.cc)
target_compile_features(frr-mgmtd-session-check PRIVATE cxx_std_20)
target_include_directories(frr-mgmtd-session-check PRIVATE plugins/frr/src)
target_compile_options(frr-mgmtd-session-check PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

add_executable(frr-mgmtd-mutation-check
  plugins/frr/src/mgmtd_mutation_probe.cc
  plugins/frr/src/frr_config.cc
  plugins/frr/src/frr_transaction.cc
  plugins/frr/src/mgmtd_session.cc
  plugins/frr/src/mgmtd_transport.cc
  plugins/frr/src/mgmtd_wire.cc)
target_compile_features(frr-mgmtd-mutation-check PRIVATE cxx_std_20)
target_include_directories(frr-mgmtd-mutation-check PRIVATE plugins/frr/src)
target_link_libraries(frr-mgmtd-mutation-check PRIVATE LibXml2::LibXml2)
target_compile_options(frr-mgmtd-mutation-check PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

set(DANGD_ROOT "" CACHE PATH "Path to a dang source tree")
set(DANGD_INCLUDE_DIR "" CACHE PATH "Directory containing dangd/plugin_api.h")
if(NOT DANGD_INCLUDE_DIR)
  if(DANGD_ROOT AND NOT IS_ABSOLUTE "${DANGD_ROOT}")
    cmake_path(ABSOLUTE_PATH DANGD_ROOT
      BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
  endif()
  find_path(DANGD_DISCOVERED_INCLUDE_DIR dangd/plugin_api.h
    HINTS "${DANGD_ROOT}" "${DANGD_ROOT}/include")
  if(DANGD_DISCOVERED_INCLUDE_DIR)
    set(DANGD_INCLUDE_DIR "${DANGD_DISCOVERED_INCLUDE_DIR}")
  endif()
endif()
if(NOT DANGD_INCLUDE_DIR)
  message(FATAL_ERROR
    "dangd/plugin_api.h was not found; set DANGD_ROOT or DANGD_INCLUDE_DIR")
endif()

file(READ plugins/example/models/dang-plugins-example.yang
  DANG_PLUGINS_EXAMPLE_YANG)
configure_file(plugins/example/src/model_source.h.in
  generated/example_model_source.h @ONLY)

add_library(dangd_example_external_plugin MODULE
  plugins/example/src/example_plugin.cc)
target_compile_features(dangd_example_external_plugin PRIVATE cxx_std_20)
target_include_directories(dangd_example_external_plugin PRIVATE
  "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_options(dangd_example_external_plugin PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
set_target_properties(dangd_example_external_plugin PROPERTIES PREFIX "")

file(READ plugins/kea/models/kea-types@2025-06-25.yang KEA_TYPES_YANG)
file(READ plugins/kea/models/kea-dhcp-types@2026-06-24.yang KEA_DHCP_TYPES_YANG)
file(READ plugins/kea/models/kea-dhcp4-server@2026-06-24.yang KEA_DHCP4_YANG)
file(READ plugins/kea/models/kea-dhcp6-server@2026-06-24.yang KEA_DHCP6_YANG)
file(READ plugins/kea/models/dang-kea-ha@2026-09-28.yang DANG_KEA_HA_YANG)
file(READ plugins/kea/models/dang-kea-instance@2026-09-28.yang
  DANG_KEA_INSTANCE_YANG)
configure_file(plugins/kea/src/kea_model_sources.h.in
  generated/kea_model_sources.h @ONLY)

file(READ plugins/rib/models/ietf-i2rs-rib@2018-09-13.yang IETF_I2RS_RIB_YANG)
file(READ plugins/rib/models/ietf-interfaces@2018-02-20.yang IETF_INTERFACES_YANG)
configure_file(plugins/rib/src/rib_model_sources.h.in
  generated/rib_model_sources.h @ONLY)

file(READ plugins/rib/models/ietf-interfaces@2018-02-20.yang
  DANGD_IETF_INTERFACES_YANG)
file(READ plugins/ip_management/models/ietf-ip@2018-02-22.yang
  DANGD_IETF_IP_YANG)
file(READ plugins/ip_management/models/iana-if-type@2026-03-17.yang
  DANGD_IANA_IF_TYPE_YANG)
configure_file(plugins/ip_management/src/ip_management_models.h.in
  generated/ip_management_models.h @ONLY)

file(READ plugins/vpp/models/dang-vpp-interfaces@2026-09-07.yang
  DANG_VPP_INTERFACES_YANG)
file(READ plugins/vpp/models/dang-vpp-interface-ownership@2026-09-06.yang
  DANG_VPP_OWNERSHIP_YANG)
configure_file(plugins/vpp/src/vpp_model_sources.h.in
  generated/vpp_model_sources.h @ONLY)

set(DANG_IP_PLATFORM_SOURCE
  plugins/ip_management/src/unsupported/backend.cc)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(DANG_IP_PLATFORM_SOURCE plugins/ip_management/src/linux/backend.cc)
elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
  set(DANG_IP_PLATFORM_SOURCE plugins/ip_management/src/freebsd/backend.cc)
endif()
add_library(dangd_ip_management_plugin MODULE
  plugins/ip_management/src/ip_management_plugin.cc
  plugins/ip_management/src/platform_config.cc
  ${DANG_IP_PLATFORM_SOURCE})
target_compile_features(dangd_ip_management_plugin PRIVATE cxx_std_20)
target_include_directories(dangd_ip_management_plugin PRIVATE
  "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated"
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(dangd_ip_management_plugin PRIVATE
  nlohmann_json::nlohmann_json pugixml::pugixml)
target_compile_options(dangd_ip_management_plugin PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
set_target_properties(dangd_ip_management_plugin PROPERTIES PREFIX "")

file(READ plugins/system/models/ietf-system@2014-08-06.yang IETF_SYSTEM_YANG)
file(READ plugins/system/models/iana-crypt-hash@2014-08-06.yang
  IANA_CRYPT_HASH_YANG)
configure_file(plugins/system/src/system_model_sources.h.in
  generated/system_model_sources.h @ONLY)

file(READ plugins/ntp/models/ietf-ntp@2022-07-05.yang IETF_NTP_YANG)
file(READ plugins/ntp/models/ietf-access-control-list@2019-03-04.yang
  IETF_ACCESS_CONTROL_LIST_YANG)
file(READ plugins/ntp/models/ietf-packet-fields@2019-03-04.yang
  IETF_PACKET_FIELDS_YANG)
file(READ plugins/ntp/models/ietf-ethertypes@2019-03-04.yang
  IETF_ETHERTYPES_YANG)
file(READ plugins/ntp/models/ietf-routing-types@2017-12-04.yang
  IETF_ROUTING_TYPES_YANG)
file(READ plugins/rib/models/ietf-interfaces@2018-02-20.yang
  NTP_IETF_INTERFACES_YANG)
file(READ plugins/system/models/ietf-system@2014-08-06.yang
  NTP_IETF_SYSTEM_YANG)
configure_file(plugins/ntp/src/ntp_model_sources.h.in
  generated/ntp_model_sources.h @ONLY)

set(DANG_NTP_PLATFORM_SOURCE
  plugins/ntp/src/unsupported/adapter_unsupported.cc)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(DANG_NTP_PLATFORM_SOURCE plugins/ntp/src/linux/adapter_linux.cc)
elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
  set(DANG_NTP_PLATFORM_SOURCE plugins/ntp/src/freebsd/adapter_freebsd.cc)
endif()

# This development target deliberately is not installed or packaged until a
# native Linux/FreeBSD adapter can acknowledge apply and rollback operations.
add_library(dangd_ntp_plugin MODULE
  plugins/common/udp_owner.cc
  plugins/common/resource_lease.cc
  plugins/common/clock_agents.cc
  plugins/ntp/src/chrony_deployment.cc
  plugins/ntp/src/chrony_preflight.cc
  plugins/ntp/src/chrony_action_adapter.cc plugins/ntp/src/chrony_transaction.cc
  plugins/ntp/src/chrony_files.cc plugins/ntp/src/managed_file.cc
  plugins/ntp/src/chrony_config.cc
  plugins/ntp/src/ntp_readiness.cc
  plugins/ntp/src/ready_time_service.cc
  plugins/ntp/src/authority_time_service.cc
  plugins/ntp/src/systemd_admission.cc
  plugins/ntp/src/unit_bound_time_service.cc
  plugins/ntp/src/verified_chrony_service.cc
  plugins/ntp/src/process_time_service.cc
  plugins/common/process_launch.cc plugins/common/process_descriptor.cc
  plugins/common/process_release.cc
  plugins/common/trusted_path.cc plugins/ntp/src/freebsd/ntpd_deployment.cc
  plugins/ntp/src/freebsd/ntpd_config.cc
  plugins/ntp/src/freebsd/ntpd_transaction.cc
  plugins/ntp/src/freebsd/ntpd_action_adapter.cc
  plugins/ntp/src/freebsd/ntpd_context.cc
  plugins/ntp/src/freebsd/ntpd_owned.cc
  plugins/ntp/src/freebsd/ntpd_owned_policy.cc
  plugins/ntp/src/ntp_adapter.cc
  plugins/ntp/src/ntp_config.cc
  plugins/ntp/src/ntp_plugin.cc
  plugins/ntp/src/ntp_outcome.cc
  ${DANG_NTP_PLATFORM_SOURCE})
target_compile_features(dangd_ntp_plugin PRIVATE cxx_std_20)
target_include_directories(dangd_ntp_plugin PRIVATE
  "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated"
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(dangd_ntp_plugin PRIVATE LibXml2::LibXml2)
target_compile_options(dangd_ntp_plugin PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
set_target_properties(dangd_ntp_plugin PROPERTIES PREFIX "")

add_library(dangd_kea_plugin MODULE
  plugins/kea/src/kea_adapter.cc
  plugins/kea/src/kea_plugin.cc)
target_compile_features(dangd_kea_plugin PRIVATE cxx_std_20)
target_include_directories(dangd_kea_plugin PRIVATE
  "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated"
  plugins/kea/src)
target_link_libraries(dangd_kea_plugin PRIVATE
  LibXml2::LibXml2 nlohmann_json::nlohmann_json)
target_compile_options(dangd_kea_plugin PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
set_target_properties(dangd_kea_plugin PROPERTIES PREFIX "")

add_library(dangd_frr_plugin MODULE
  plugins/frr/src/frr_config.cc
  plugins/frr/src/frr_operational.cc
  plugins/frr/src/frr_plugin.cc
  plugins/frr/src/frr_transaction.cc
  plugins/frr/src/mgmtd_session.cc
  plugins/frr/src/mgmtd_transport.cc
  plugins/frr/src/mgmtd_wire.cc
  plugins/frr/src/schema_inventory.cc)
target_compile_features(dangd_frr_plugin PRIVATE cxx_std_20)
target_include_directories(dangd_frr_plugin PRIVATE
  "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}" plugins/frr/src)
target_link_libraries(dangd_frr_plugin PRIVATE LibXml2::LibXml2)
target_compile_options(dangd_frr_plugin PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
set_target_properties(dangd_frr_plugin PROPERTIES PREFIX "")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(vpp-ownership-inventory
    plugins/vpp/src/inventory_probe.cc
    plugins/vpp/src/ownership_inventory.cc)
  target_compile_features(vpp-ownership-inventory PRIVATE cxx_std_20)
  target_include_directories(vpp-ownership-inventory PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_compile_options(vpp-ownership-inventory PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

  # VAPI is optional so the other plugins remain buildable on distributions
  # for which FD.io does not publish a matching development package.
  find_path(DANG_VPP_VAPI_INCLUDE_DIR vapi/vapi.hpp)
  find_library(DANG_VPP_VAPI_CLIENT_LIBRARY vapiclient)
  if(DANG_VPP_VAPI_INCLUDE_DIR AND DANG_VPP_VAPI_CLIENT_LIBRARY)
    add_library(dang_vpp_vapi_client STATIC
      plugins/vpp/src/vapi_vpp_client.cc)
    target_compile_features(dang_vpp_vapi_client PRIVATE cxx_std_20)
    target_include_directories(dang_vpp_vapi_client PUBLIC
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(dang_vpp_vapi_client SYSTEM PRIVATE
      "${DANG_VPP_VAPI_INCLUDE_DIR}")
    target_link_libraries(dang_vpp_vapi_client PUBLIC
      "${DANG_VPP_VAPI_CLIENT_LIBRARY}")
    target_compile_options(dang_vpp_vapi_client PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    set_target_properties(dang_vpp_vapi_client PROPERTIES
      POSITION_INDEPENDENT_CODE ON)
    add_executable(vpp-vapi-loopback-check
      plugins/vpp/src/vapi_loopback_probe.cc
      plugins/vpp/src/loopback_transaction.cc)
    target_compile_features(vpp-vapi-loopback-check PRIVATE cxx_std_20)
    target_include_directories(vpp-vapi-loopback-check PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(vpp-vapi-loopback-check PRIVATE
      dang_vpp_vapi_client)
    target_compile_options(vpp-vapi-loopback-check PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_library(dangd_vpp_plugin MODULE
      plugins/vpp/src/vpp_plugin.cc
      plugins/vpp/src/loopback_plan.cc
      plugins/vpp/src/ownership_inventory.cc
      plugins/vpp/src/ownership_policy.cc)
    target_compile_features(dangd_vpp_plugin PRIVATE cxx_std_20)
    target_include_directories(dangd_vpp_plugin PRIVATE
      "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated"
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(dangd_vpp_plugin PRIVATE
      dang_vpp_vapi_client LibXml2::LibXml2)
    target_compile_options(dangd_vpp_plugin PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    set_target_properties(dangd_vpp_plugin PROPERTIES PREFIX "")
  endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
  add_library(dangd_rib_plugin MODULE plugins/rib/src/rib_plugin.cc
    plugins/rib/src/rib_config.cc plugins/rib/src/platform_executor.cc
    plugins/rib/src/route_observer.cc plugins/rib/src/rib_rpc.cc
    plugins/rib/src/rib_persistence.cc plugins/rib/src/rib_mapping.cc
    plugins/rib/src/linux/platform_linux.cc
    plugins/rib/src/freebsd/platform_freebsd.cc
    plugins/rib/src/freebsd/route_netlink.cc)
  target_compile_features(dangd_rib_plugin PRIVATE cxx_std_20)
  target_include_directories(dangd_rib_plugin PRIVATE "${DANGD_INCLUDE_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(dangd_rib_plugin PRIVATE LibXml2::LibXml2
    nlohmann_json::nlohmann_json)
  target_compile_options(dangd_rib_plugin PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  set_target_properties(dangd_rib_plugin PROPERTIES PREFIX "")
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(DANG_SYSTEM_PLATFORM_SOURCE
      plugins/system/src/linux/platform_linux.cc plugins/common/systemd_unit.cc)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(DANG_SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
    target_sources(dangd_ntp_plugin PRIVATE plugins/common/systemd_unit.cc)
    target_sources(dangd_ntp_plugin PRIVATE plugins/ntp/src/linux/chrony_process.cc
      plugins/common/process_credentials.cc plugins/common/process_namespaces.cc
      plugins/common/process_cgroup.cc plugins/common/cgroup_identity.cc)
    target_link_libraries(dangd_ntp_plugin PRIVATE PkgConfig::DANG_SYSTEMD)
    set(DANG_SYSTEM_PLATFORM_LIBRARIES PkgConfig::DANG_SYSTEMD)
    find_library(DANG_CRYPT_LIBRARY crypt REQUIRED)
  else()
    set(DANG_SYSTEM_PLATFORM_SOURCE
      plugins/system/src/freebsd/platform_freebsd.cc
      plugins/system/src/freebsd/service_runner.cc)
    set(DANG_SYSTEM_PLATFORM_LIBRARIES "")
    find_library(DANG_CRYPT_LIBRARY crypt REQUIRED)
  endif()
  add_library(dangd_system_plugin MODULE
    plugins/system/src/auth_server.cc
    plugins/system/src/platform.cc
    plugins/system/src/system_config.cc
    plugins/system/src/system_plugin.cc
    ${DANG_SYSTEM_PLATFORM_SOURCE})
  target_compile_features(dangd_system_plugin PRIVATE cxx_std_20)
  target_include_directories(dangd_system_plugin PRIVATE
    "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(dangd_system_plugin PRIVATE
    LibXml2::LibXml2 ${DANG_CRYPT_LIBRARY}
    ${DANG_SYSTEM_PLATFORM_LIBRARIES})
  target_compile_options(dangd_system_plugin PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  set_target_properties(dangd_system_plugin PROPERTIES PREFIX "")

  find_path(DANG_PAM_INCLUDE_DIR security/pam_modules.h REQUIRED)
  find_library(DANG_PAM_LIBRARY pam REQUIRED)
  add_library(pam_dangd MODULE pam/pam_dangd.cc)
  target_compile_features(pam_dangd PRIVATE cxx_std_20)
  target_include_directories(pam_dangd PRIVATE
    "${DANG_PAM_INCLUDE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(pam_dangd PRIVATE "${DANG_PAM_LIBRARY}")
  target_compile_options(pam_dangd PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  set_target_properties(pam_dangd PROPERTIES PREFIX "")
endif()

if(BUILD_TESTING)
  find_package(GTest REQUIRED)
  if(TARGET vpp-ownership-inventory)
    add_test(NAME vpp_ownership_inventory_read_only
      COMMAND vpp-ownership-inventory)
    add_executable(vpp_ownership_policy_test
      tests/vpp_ownership_policy_test.cc
      plugins/vpp/src/ownership_policy.cc)
    target_compile_features(vpp_ownership_policy_test PRIVATE cxx_std_20)
    target_include_directories(vpp_ownership_policy_test PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(vpp_ownership_policy_test PRIVATE
      GTest::gtest_main LibXml2::LibXml2)
    target_compile_options(vpp_ownership_policy_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME vpp_ownership_policy_validation
      COMMAND vpp_ownership_policy_test)
    add_executable(vpp_loopback_transaction_test
      tests/vpp_loopback_transaction_test.cc
      plugins/vpp/src/loopback_transaction.cc)
    target_compile_features(vpp_loopback_transaction_test PRIVATE cxx_std_20)
    target_include_directories(vpp_loopback_transaction_test PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(vpp_loopback_transaction_test PRIVATE
      GTest::gtest_main)
    target_compile_options(vpp_loopback_transaction_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME vpp_loopback_transaction
      COMMAND vpp_loopback_transaction_test)
    add_executable(vpp_loopback_plan_test
      tests/vpp_loopback_plan_test.cc
      plugins/vpp/src/loopback_plan.cc)
    target_compile_features(vpp_loopback_plan_test PRIVATE cxx_std_20)
    target_include_directories(vpp_loopback_plan_test PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(vpp_loopback_plan_test PRIVATE
      GTest::gtest_main LibXml2::LibXml2)
    target_compile_options(vpp_loopback_plan_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME vpp_loopback_plan COMMAND vpp_loopback_plan_test)
    if(TARGET dangd_vpp_plugin)
      add_test(NAME vpp_plugin_discovery COMMAND plugin_loader_smoke_test
        $<TARGET_FILE:dangd_vpp_plugin> dang-vpp dang-vpp-interfaces)
      add_executable(vpp_plugin_live_test tests/vpp_plugin_live_test.cc)
      target_compile_features(vpp_plugin_live_test PRIVATE cxx_std_20)
      target_include_directories(vpp_plugin_live_test PRIVATE
        "${DANGD_INCLUDE_DIR}")
      target_link_libraries(vpp_plugin_live_test PRIVATE "${CMAKE_DL_LIBS}")
      target_compile_options(vpp_plugin_live_test PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
  endif()
  add_executable(plugin_loader_smoke_test tests/plugin_loader_smoke_test.cc)
  target_compile_features(plugin_loader_smoke_test PRIVATE cxx_std_20)
  target_include_directories(plugin_loader_smoke_test PRIVATE
    "${DANGD_INCLUDE_DIR}")
  target_link_libraries(plugin_loader_smoke_test PRIVATE "${CMAKE_DL_LIBS}")
  target_compile_options(plugin_loader_smoke_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME external_example_plugin_discovery
    COMMAND plugin_loader_smoke_test
      $<TARGET_FILE:dangd_example_external_plugin>
      dang-plugins-example dang-plugins-example)
  add_test(NAME kea_plugin_discovery
    COMMAND plugin_loader_smoke_test $<TARGET_FILE:dangd_kea_plugin>
      dang-kea kea-types)
  add_test(NAME kea_ha_plugin_discovery
    COMMAND plugin_loader_smoke_test $<TARGET_FILE:dangd_kea_plugin>
      dang-kea dang-kea-ha 2026-09-28)
  add_test(NAME kea_instance_plugin_discovery
    COMMAND plugin_loader_smoke_test $<TARGET_FILE:dangd_kea_plugin>
      dang-kea dang-kea-instance 2026-09-28)
  add_test(NAME ip_management_plugin_discovery
    COMMAND plugin_loader_smoke_test $<TARGET_FILE:dangd_ip_management_plugin>
      dangd-ip-management ietf-ip)
  add_executable(ip_management_plugin_contract_test
    tests/ip_management_plugin_contract_test.cc)
  target_compile_features(ip_management_plugin_contract_test PRIVATE cxx_std_20)
  target_include_directories(ip_management_plugin_contract_test PRIVATE
    "${DANGD_INCLUDE_DIR}")
  target_link_libraries(ip_management_plugin_contract_test PRIVATE
    "${CMAKE_DL_LIBS}")
  target_compile_options(ip_management_plugin_contract_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME ip_management_empty_startup_state
    COMMAND ip_management_plugin_contract_test
      $<TARGET_FILE:dangd_ip_management_plugin>)

  add_executable(ip_management_platform_test
    tests/ip_management_platform_test.cc
    plugins/ip_management/src/platform_config.cc)
  target_compile_features(ip_management_platform_test PRIVATE cxx_std_20)
  target_include_directories(ip_management_platform_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ip_management_platform_test PRIVATE
    GTest::gtest_main pugixml::pugixml)
  target_compile_options(ip_management_platform_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME ip_management_configuration_parser
    COMMAND ip_management_platform_test)

  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(ip_management_native_test tests/linux_ip_backend_test.cc
      plugins/ip_management/src/linux/backend.cc
      plugins/ip_management/src/platform_config.cc)
  elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    add_executable(ip_management_native_test tests/freebsd_ip_backend_test.cc
      plugins/ip_management/src/freebsd/backend.cc
      plugins/ip_management/src/platform_config.cc)
  endif()
  if(TARGET ip_management_native_test)
    target_compile_features(ip_management_native_test PRIVATE cxx_std_20)
    target_include_directories(ip_management_native_test PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(ip_management_native_test PRIVATE
      GTest::gtest_main pugixml::pugixml)
    target_compile_options(ip_management_native_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME ip_management_native_backend COMMAND ip_management_native_test)
  endif()

  if(TARGET dangd_rib_plugin)
    add_executable(rib_plugin_contract_test tests/rib_plugin_contract_test.cc)
    target_compile_features(rib_plugin_contract_test PRIVATE cxx_std_20)
    target_include_directories(rib_plugin_contract_test PRIVATE "${DANGD_INCLUDE_DIR}")
    target_link_libraries(rib_plugin_contract_test PRIVATE "${CMAKE_DL_LIBS}")
    target_compile_options(rib_plugin_contract_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME rfc8431_plugin_contract COMMAND rib_plugin_contract_test
      $<TARGET_FILE:dangd_rib_plugin>)
    set_tests_properties(rfc8431_plugin_contract PROPERTIES ENVIRONMENT
      "DANG_RIB_REGISTRY_FILE=${CMAKE_CURRENT_BINARY_DIR}/rib-plugin-contract-registry.json")
    add_executable(rib_plugin_native_test tests/rib_plugin_native_test.cc)
    target_compile_features(rib_plugin_native_test PRIVATE cxx_std_20)
    target_include_directories(rib_plugin_native_test PRIVATE "${DANGD_INCLUDE_DIR}")
    target_link_libraries(rib_plugin_native_test PRIVATE "${CMAKE_DL_LIBS}")
    target_compile_options(rib_plugin_native_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_executable(rib_plugin_load_balance_native_test
      tests/rib_plugin_load_balance_native_test.cc)
    target_compile_features(rib_plugin_load_balance_native_test PRIVATE cxx_std_20)
    target_include_directories(rib_plugin_load_balance_native_test PRIVATE
      "${DANGD_INCLUDE_DIR}")
    target_link_libraries(rib_plugin_load_balance_native_test PRIVATE
      "${CMAKE_DL_LIBS}")
    target_compile_options(rib_plugin_load_balance_native_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()

  add_executable(kea_adapter_test
    tests/kea_adapter_test.cc plugins/kea/src/kea_adapter.cc)
  target_compile_features(kea_adapter_test PRIVATE cxx_std_20)
  target_include_directories(kea_adapter_test PRIVATE plugins/kea/src)
  target_link_libraries(kea_adapter_test PRIVATE
    LibXml2::LibXml2 nlohmann_json::nlohmann_json Threads::Threads)
  target_compile_options(kea_adapter_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME kea_xml_to_control_json COMMAND kea_adapter_test)

  add_executable(ntp_config_test
    tests/ntp_config_test.cc plugins/ntp/src/ntp_config.cc)
  target_compile_features(ntp_config_test PRIVATE cxx_std_20)
  target_include_directories(ntp_config_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_config_test PRIVATE
    LibXml2::LibXml2 GTest::gtest_main)
  target_compile_options(ntp_config_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_configuration_planning COMMAND ntp_config_test)
  add_executable(ntp_readiness_test tests/ntp_readiness_test.cc
    plugins/ntp/src/ntp_readiness.cc)
  target_compile_features(ntp_readiness_test PRIVATE cxx_std_20)
  target_include_directories(ntp_readiness_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_readiness_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_readiness_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_local_endpoint_readiness COMMAND ntp_readiness_test)
  add_executable(ntp_chrony_config_test
    tests/ntp_chrony_config_test.cc plugins/ntp/src/chrony_config.cc)
  target_compile_features(ntp_chrony_config_test PRIVATE cxx_std_20)
  target_include_directories(ntp_chrony_config_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_chrony_config_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_chrony_config_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_chrony_translation COMMAND ntp_chrony_config_test)
  add_executable(ntp_ntpd_config_test tests/ntp_ntpd_config_test.cc
    plugins/ntp/src/freebsd/ntpd_config.cc plugins/ntp/src/ntp_adapter.cc
    plugins/ntp/src/freebsd/adapter_freebsd.cc)
  target_compile_features(ntp_ntpd_config_test PRIVATE cxx_std_20)
  target_include_directories(ntp_ntpd_config_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_ntpd_config_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_ntpd_config_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_ntpd_translation COMMAND ntp_ntpd_config_test)
  add_executable(ntp_ntpd_deployment_test tests/ntp_ntpd_deployment_test.cc
    plugins/common/trusted_path.cc plugins/ntp/src/freebsd/ntpd_deployment.cc)
  target_compile_features(ntp_ntpd_deployment_test PRIVATE cxx_std_20)
  target_include_directories(ntp_ntpd_deployment_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_ntpd_deployment_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_ntpd_deployment_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_ntpd_deployment_trust COMMAND ntp_ntpd_deployment_test)
  if(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    # Explicit root-only live test: private VNET, denied clock grants; not CTest.
    add_executable(ntp_ntpd_vnet_native_test tests/ntp_ntpd_vnet_native_test.cc
      plugins/common/process_launch.cc plugins/common/process_descriptor.cc
      plugins/common/process_release.cc plugins/common/trusted_path.cc
      plugins/ntp/src/process_time_service.cc plugins/ntp/src/ready_time_service.cc
      plugins/ntp/src/ntp_readiness.cc plugins/ntp/src/managed_file.cc
      plugins/ntp/src/freebsd/ntpd_config.cc plugins/ntp/src/freebsd/ntpd_deployment.cc
      plugins/ntp/src/freebsd/ntpd_transaction.cc)
    target_sources(ntp_ntpd_vnet_native_test PRIVATE
      plugins/ntp/src/authority_time_service.cc
      plugins/common/udp_owner.cc
      plugins/common/resource_lease.cc
      plugins/common/clock_agents.cc
      plugins/ntp/src/freebsd/ntpd_owned.cc
      plugins/ntp/src/freebsd/ntpd_owned_policy.cc
      plugins/ntp/src/ntp_outcome.cc
      plugins/ntp/src/freebsd/ntpd_context.cc
      plugins/ntp/src/freebsd/ntpd_action_adapter.cc plugins/ntp/src/freebsd/adapter_freebsd.cc
      plugins/ntp/src/ntp_adapter.cc plugins/ntp/src/ntp_config.cc)
    target_compile_features(ntp_ntpd_vnet_native_test PRIVATE cxx_std_20)
    target_include_directories(ntp_ntpd_vnet_native_test PRIVATE "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(ntp_ntpd_vnet_native_test PRIVATE pthread LibXml2::LibXml2 "${CMAKE_DL_LIBS}")
    target_compile_options(ntp_ntpd_vnet_native_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_executable(process_clock_jail_native_test tests/process_clock_jail_native_test.cc
      plugins/ntp/src/process_time_service.cc plugins/common/process_launch.cc
      plugins/common/process_descriptor.cc plugins/common/process_release.cc)
    target_compile_features(process_clock_jail_native_test PRIVATE cxx_std_20)
    target_link_libraries(process_clock_jail_native_test PRIVATE pthread)
    target_include_directories(process_clock_jail_native_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(process_clock_jail_native_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    # Explicit root-only disposable-jail test, excluded from normal CTest.
    # Explicit privileged file preflight, never normal CTest or daemon launch.
    add_executable(ntp_ntpd_deployment_native_test
      tests/ntp_ntpd_deployment_native_test.cc plugins/common/trusted_path.cc
      plugins/ntp/src/freebsd/ntpd_deployment.cc)
    target_compile_features(ntp_ntpd_deployment_native_test PRIVATE cxx_std_20)
    target_include_directories(ntp_ntpd_deployment_native_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(ntp_ntpd_deployment_native_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
  add_executable(ntp_chrony_preflight_test tests/ntp_chrony_preflight_test.cc plugins/ntp/src/chrony_preflight.cc)
  target_compile_features(ntp_chrony_preflight_test PRIVATE cxx_std_20)
  target_include_directories(ntp_chrony_preflight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_chrony_preflight_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_chrony_preflight_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_chrony_ownership_preflight COMMAND ntp_chrony_preflight_test)
  add_executable(ntp_chrony_deployment_test tests/ntp_chrony_deployment_test.cc plugins/ntp/src/chrony_deployment.cc)
  target_compile_features(ntp_chrony_deployment_test PRIVATE cxx_std_20)
  target_include_directories(ntp_chrony_deployment_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_chrony_deployment_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_chrony_deployment_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_chrony_deployment_trust COMMAND ntp_chrony_deployment_test)
  add_executable(ntp_managed_file_test
    tests/ntp_managed_file_test.cc plugins/ntp/src/managed_file.cc)
  target_compile_features(ntp_managed_file_test PRIVATE cxx_std_20)
  target_include_directories(ntp_managed_file_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_managed_file_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_managed_file_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_managed_file_rollback COMMAND ntp_managed_file_test)
  add_executable(ntp_chrony_files_test tests/ntp_chrony_files_test.cc
    plugins/ntp/src/chrony_files.cc plugins/ntp/src/managed_file.cc)
  target_compile_features(ntp_chrony_files_test PRIVATE cxx_std_20)
  target_include_directories(ntp_chrony_files_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_chrony_files_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_chrony_files_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_chrony_file_transaction COMMAND ntp_chrony_files_test)
  add_executable(ntp_chrony_transaction_test tests/ntp_chrony_transaction_test.cc
    plugins/ntp/src/chrony_transaction.cc plugins/ntp/src/chrony_files.cc
    plugins/ntp/src/managed_file.cc)
  target_compile_features(ntp_chrony_transaction_test PRIVATE cxx_std_20)
  target_include_directories(ntp_chrony_transaction_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_chrony_transaction_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_chrony_transaction_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_chrony_service_transaction COMMAND ntp_chrony_transaction_test)
  add_executable(ntp_ntpd_transaction_test tests/ntp_ntpd_transaction_test.cc
    plugins/ntp/src/freebsd/ntpd_transaction.cc plugins/ntp/src/managed_file.cc)
  target_compile_features(ntp_ntpd_transaction_test PRIVATE cxx_std_20)
  target_include_directories(ntp_ntpd_transaction_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_ntpd_transaction_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_ntpd_transaction_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_ntpd_service_transaction COMMAND ntp_ntpd_transaction_test)
  add_executable(ntp_ntpd_action_adapter_test tests/ntp_ntpd_action_adapter_test.cc
    plugins/ntp/src/authority_time_service.cc plugins/ntp/src/ready_time_service.cc
    plugins/ntp/src/ntp_readiness.cc
    plugins/common/resource_lease.cc plugins/common/trusted_path.cc
    tests/ntp_ntpd_context_test.cc plugins/ntp/src/freebsd/ntpd_context.cc
    plugins/ntp/src/freebsd/ntpd_action_adapter.cc plugins/ntp/src/freebsd/ntpd_transaction.cc
    plugins/ntp/src/freebsd/ntpd_config.cc plugins/ntp/src/freebsd/adapter_freebsd.cc
    plugins/ntp/src/ntp_adapter.cc plugins/ntp/src/ntp_config.cc plugins/ntp/src/managed_file.cc)
  target_compile_features(ntp_ntpd_action_adapter_test PRIVATE cxx_std_20)
  target_include_directories(ntp_ntpd_action_adapter_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_ntpd_action_adapter_test PRIVATE LibXml2::LibXml2 GTest::gtest_main)
  target_compile_options(ntp_ntpd_action_adapter_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_ntpd_ordered_action_recovery COMMAND ntp_ntpd_action_adapter_test)
  add_executable(ntp_outcome_test tests/ntp_outcome_test.cc plugins/ntp/src/ntp_outcome.cc
    plugins/ntp/src/freebsd/ntpd_context.cc
    plugins/ntp/src/freebsd/ntpd_action_adapter.cc plugins/ntp/src/freebsd/ntpd_transaction.cc
    plugins/ntp/src/freebsd/ntpd_config.cc plugins/ntp/src/freebsd/adapter_freebsd.cc
    plugins/ntp/src/ntp_adapter.cc plugins/ntp/src/ntp_config.cc plugins/ntp/src/managed_file.cc)
  target_compile_features(ntp_outcome_test PRIVATE cxx_std_20)
  target_include_directories(ntp_outcome_test PRIVATE "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_outcome_test PRIVATE LibXml2::LibXml2 GTest::gtest_main)
  target_compile_options(ntp_outcome_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_native_prepared_outcomes COMMAND ntp_outcome_test)
  add_executable(ntp_owned_policy_test tests/ntp_owned_policy_test.cc
    plugins/ntp/src/freebsd/ntpd_owned_policy.cc)
  target_compile_features(ntp_owned_policy_test PRIVATE cxx_std_20)
  target_include_directories(ntp_owned_policy_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_owned_policy_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_owned_policy_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_explicit_clock_policy COMMAND ntp_owned_policy_test)
  add_executable(clock_agents_test tests/clock_agents_test.cc
    plugins/common/clock_agents.cc plugins/common/process_launch.cc
    plugins/common/process_descriptor.cc)
  target_compile_features(clock_agents_test PRIVATE cxx_std_20)
  target_include_directories(clock_agents_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(clock_agents_test PRIVATE GTest::gtest_main)
  target_compile_options(clock_agents_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_clock_agent_exclusion COMMAND clock_agents_test)
  add_executable(systemd_fence_policy_test tests/systemd_fence_policy_test.cc)
  target_compile_features(systemd_fence_policy_test PRIVATE cxx_std_20)
  target_include_directories(systemd_fence_policy_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(systemd_fence_policy_test PRIVATE GTest::gtest_main)
  target_compile_options(systemd_fence_policy_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_persistent_service_fence_policy COMMAND systemd_fence_policy_test)
  add_executable(ntp_systemd_admission_test tests/ntp_systemd_admission_test.cc
    plugins/ntp/src/systemd_admission.cc plugins/ntp/src/authority_time_service.cc)
  target_compile_features(ntp_systemd_admission_test PRIVATE cxx_std_20)
  target_include_directories(ntp_systemd_admission_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_systemd_admission_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_systemd_admission_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ntp_systemd_admission_test PRIVATE plugins/common/systemd_unit.cc)
    target_link_libraries(ntp_systemd_admission_test PRIVATE PkgConfig::DANG_SYSTEMD)
  endif()
  add_test(NAME rfc9249_explicit_systemd_admission COMMAND ntp_systemd_admission_test)
  add_executable(ntp_unit_bound_time_service_test tests/ntp_unit_bound_time_service_test.cc
    plugins/ntp/src/unit_bound_time_service.cc plugins/ntp/src/systemd_admission.cc
    plugins/ntp/src/authority_time_service.cc)
  target_compile_features(ntp_unit_bound_time_service_test PRIVATE cxx_std_20)
  target_include_directories(ntp_unit_bound_time_service_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_unit_bound_time_service_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_unit_bound_time_service_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ntp_unit_bound_time_service_test PRIVATE plugins/common/systemd_unit.cc)
    target_link_libraries(ntp_unit_bound_time_service_test PRIVATE PkgConfig::DANG_SYSTEMD)
  endif()
  add_test(NAME rfc9249_canonical_unit_lifecycle COMMAND ntp_unit_bound_time_service_test)
  add_executable(ntp_verified_chrony_test tests/ntp_verified_chrony_test.cc
    plugins/common/udp_owner.cc plugins/common/process_descriptor.cc
    plugins/ntp/src/verified_chrony_service.cc plugins/ntp/src/unit_bound_time_service.cc
    plugins/ntp/src/systemd_admission.cc plugins/ntp/src/authority_time_service.cc
    plugins/ntp/src/ready_time_service.cc plugins/ntp/src/ntp_readiness.cc)
  target_compile_features(ntp_verified_chrony_test PRIVATE cxx_std_20)
  target_include_directories(ntp_verified_chrony_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_verified_chrony_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_verified_chrony_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ntp_verified_chrony_test PRIVATE plugins/common/systemd_unit.cc
      plugins/common/trusted_path.cc plugins/ntp/src/chrony_deployment.cc
      plugins/ntp/src/chrony_preflight.cc plugins/ntp/src/linux/chrony_process.cc
      plugins/common/process_credentials.cc plugins/common/process_namespaces.cc
      plugins/common/process_cgroup.cc plugins/common/cgroup_identity.cc)
    target_link_libraries(ntp_verified_chrony_test PRIVATE PkgConfig::DANG_SYSTEMD)
  endif()
  add_test(NAME rfc9249_verified_chrony_execution COMMAND ntp_verified_chrony_test)
  add_executable(process_credentials_test tests/process_credentials_test.cc plugins/common/process_credentials.cc)
  target_compile_features(process_credentials_test PRIVATE cxx_std_20)
  target_include_directories(process_credentials_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(process_credentials_test PRIVATE GTest::gtest_main)
  target_compile_options(process_credentials_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_process_credential_snapshot COMMAND process_credentials_test)
  add_executable(process_namespaces_test tests/process_namespaces_test.cc plugins/common/process_namespaces.cc)
  target_compile_features(process_namespaces_test PRIVATE cxx_std_20)
  target_include_directories(process_namespaces_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(process_namespaces_test PRIVATE GTest::gtest_main)
  target_compile_options(process_namespaces_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_process_namespace_snapshot COMMAND process_namespaces_test)
  add_executable(process_cgroup_test tests/process_cgroup_test.cc plugins/common/process_cgroup.cc
    plugins/common/cgroup_identity.cc)
  target_compile_features(process_cgroup_test PRIVATE cxx_std_20)
  target_include_directories(process_cgroup_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(process_cgroup_test PRIVATE GTest::gtest_main)
  target_compile_options(process_cgroup_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_process_cgroup_snapshot COMMAND process_cgroup_test)
  add_executable(resource_lease_test tests/resource_lease_test.cc
    plugins/common/resource_lease.cc plugins/common/trusted_path.cc)
  target_compile_features(resource_lease_test PRIVATE cxx_std_20)
  target_include_directories(resource_lease_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(resource_lease_test PRIVATE GTest::gtest_main)
  target_compile_options(resource_lease_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_cooperative_resource_lease COMMAND resource_lease_test)
  add_executable(udp_owner_test tests/udp_owner_test.cc
    plugins/common/udp_owner.cc plugins/common/process_descriptor.cc)
  target_compile_features(udp_owner_test PRIVATE cxx_std_20)
  target_include_directories(udp_owner_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(udp_owner_test PRIVATE GTest::gtest_main)
  target_compile_options(udp_owner_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_udp_owner COMMAND udp_owner_test)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    add_executable(udp_owner_native_test tests/udp_owner_native_test.cc
      plugins/common/udp_owner.cc plugins/common/process_descriptor.cc plugins/common/process_release.cc)
    target_compile_features(udp_owner_native_test PRIVATE cxx_std_20)
    target_include_directories(udp_owner_native_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(udp_owner_native_test PRIVATE GTest::gtest_main)
    target_compile_options(udp_owner_native_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME native_udp_owner_contract COMMAND udp_owner_native_test)
  endif()
  add_executable(ntp_authority_time_service_test tests/ntp_authority_time_service_test.cc
    plugins/ntp/src/authority_time_service.cc plugins/ntp/src/ready_time_service.cc
    plugins/ntp/src/ntp_readiness.cc)
  target_compile_features(ntp_authority_time_service_test PRIVATE cxx_std_20)
  target_include_directories(ntp_authority_time_service_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_authority_time_service_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_authority_time_service_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_retained_activation_authority COMMAND ntp_authority_time_service_test)
  add_executable(ntp_ready_time_service_test tests/ntp_ready_time_service_test.cc
    plugins/ntp/src/ready_time_service.cc plugins/ntp/src/ntp_readiness.cc
    plugins/ntp/src/authority_time_service.cc
    plugins/ntp/src/freebsd/ntpd_transaction.cc plugins/ntp/src/managed_file.cc)
  target_compile_features(ntp_ready_time_service_test PRIVATE cxx_std_20)
  target_include_directories(ntp_ready_time_service_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_ready_time_service_test PRIVATE GTest::gtest_main)
  target_compile_options(ntp_ready_time_service_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_readiness_transaction_acknowledgement COMMAND ntp_ready_time_service_test)
  add_executable(process_descriptor_policy_test tests/process_descriptor_policy_test.cc
    plugins/common/process_descriptor.cc)
  target_compile_features(process_descriptor_policy_test PRIVATE cxx_std_20)
  target_include_directories(process_descriptor_policy_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(process_descriptor_policy_test PRIVATE GTest::gtest_main)
  target_compile_options(process_descriptor_policy_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_process_descriptor_rejection_policy COMMAND process_descriptor_policy_test)
  add_executable(process_launch_policy_test tests/process_launch_policy_test.cc
    plugins/common/process_launch.cc plugins/common/process_descriptor.cc)
  target_compile_features(process_launch_policy_test PRIVATE cxx_std_20)
  target_include_directories(process_launch_policy_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(process_launch_policy_test PRIVATE GTest::gtest_main)
  target_compile_options(process_launch_policy_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME native_process_launch_rejection_policy COMMAND process_launch_policy_test)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    add_executable(process_launch_fixture tests/process_launch_fixture.cc)
    if(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
      add_dependencies(process_clock_jail_native_test process_launch_fixture)
    endif()
    target_compile_features(process_launch_fixture PRIVATE cxx_std_20)
    target_compile_options(process_launch_fixture PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_executable(process_launch_test tests/process_launch_test.cc
      plugins/common/process_launch.cc plugins/common/process_descriptor.cc)
    target_compile_features(process_launch_test PRIVATE cxx_std_20)
    target_include_directories(process_launch_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(process_launch_test PRIVATE GTest::gtest_main)
    target_compile_options(process_launch_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_dependencies(process_launch_test process_launch_fixture)
    add_executable(ntp_process_time_service_test tests/ntp_process_time_service_test.cc
      plugins/ntp/src/process_time_service.cc plugins/common/process_launch.cc
      plugins/common/process_descriptor.cc plugins/common/process_release.cc)
    target_compile_features(ntp_process_time_service_test PRIVATE cxx_std_20)
    target_include_directories(ntp_process_time_service_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(ntp_process_time_service_test PRIVATE GTest::gtest_main)
    target_compile_options(ntp_process_time_service_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_dependencies(ntp_process_time_service_test process_launch_fixture)
    add_test(NAME rfc9249_owned_process_lifecycle COMMAND "${CMAKE_COMMAND}" -E env
      "DANG_TEST_PROCESS_FIXTURE=$<TARGET_FILE:process_launch_fixture>" "$<TARGET_FILE:ntp_process_time_service_test>")
    add_test(NAME native_process_launch_contract COMMAND "${CMAKE_COMMAND}" -E env
      "DANG_TEST_PROCESS_FIXTURE=$<TARGET_FILE:process_launch_fixture>" "$<TARGET_FILE:process_launch_test>")
    add_executable(process_descriptor_test tests/process_descriptor_test.cc
      plugins/common/process_descriptor.cc)
    target_compile_features(process_descriptor_test PRIVATE cxx_std_20)
    target_include_directories(process_descriptor_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(process_descriptor_test PRIVATE GTest::gtest_main)
    target_compile_options(process_descriptor_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME native_process_descriptor_contract COMMAND process_descriptor_test)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(systemd_fence_native_test tests/systemd_fence_native_test.cc
      plugins/common/udp_owner.cc plugins/common/process_descriptor.cc
      plugins/common/systemd_unit.cc plugins/ntp/src/systemd_admission.cc
      plugins/ntp/src/unit_bound_time_service.cc
      plugins/ntp/src/verified_chrony_service.cc plugins/common/trusted_path.cc
      plugins/ntp/src/chrony_deployment.cc plugins/ntp/src/chrony_preflight.cc
      plugins/ntp/src/linux/chrony_process.cc plugins/common/process_credentials.cc
      plugins/common/process_namespaces.cc plugins/common/process_cgroup.cc plugins/common/cgroup_identity.cc
      plugins/ntp/src/authority_time_service.cc
      plugins/ntp/src/ready_time_service.cc plugins/ntp/src/ntp_readiness.cc)
    target_compile_features(systemd_fence_native_test PRIVATE cxx_std_20)
    target_include_directories(systemd_fence_native_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(systemd_fence_native_test PRIVATE PkgConfig::DANG_SYSTEMD Threads::Threads)
    target_compile_options(systemd_fence_native_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    # Root-only explicit test; masks only its unique disposable service, never CTest.
    add_executable(ntp_systemd_native_test tests/ntp_systemd_native_test.cc
      plugins/common/systemd_unit.cc)
    target_compile_features(ntp_systemd_native_test PRIVATE cxx_std_20)
    target_include_directories(ntp_systemd_native_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(ntp_systemd_native_test PRIVATE PkgConfig::DANG_SYSTEMD)
    target_compile_options(ntp_systemd_native_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    # Explicit privileged execution only; default CTest never mutates services.
    add_executable(ntp_plugin_native_test tests/ntp_plugin_native_test.cc plugins/common/systemd_unit.cc
      plugins/common/udp_owner.cc plugins/common/process_descriptor.cc
      plugins/ntp/src/linux/chrony_process.cc plugins/common/process_credentials.cc
      plugins/common/process_namespaces.cc plugins/common/process_cgroup.cc plugins/common/cgroup_identity.cc)
    target_compile_features(ntp_plugin_native_test PRIVATE cxx_std_20)
    target_include_directories(ntp_plugin_native_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${DANGD_INCLUDE_DIR}")
    target_link_libraries(ntp_plugin_native_test PRIVATE PkgConfig::DANG_SYSTEMD "${CMAKE_DL_LIBS}")
    target_compile_options(ntp_plugin_native_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
  add_executable(ntp_adapter_test
    plugins/ntp/src/chrony_deployment.cc
    plugins/ntp/src/chrony_preflight.cc
    tests/ntp_adapter_test.cc
    plugins/ntp/src/ntp_config.cc
    plugins/ntp/src/chrony_action_adapter.cc plugins/ntp/src/chrony_transaction.cc
    plugins/ntp/src/chrony_files.cc plugins/ntp/src/managed_file.cc
    plugins/ntp/src/chrony_config.cc
    plugins/ntp/src/freebsd/ntpd_config.cc
    plugins/ntp/src/ntp_adapter.cc
    ${DANG_NTP_PLATFORM_SOURCE})
  target_compile_features(ntp_adapter_test PRIVATE cxx_std_20)
  target_include_directories(ntp_adapter_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(ntp_adapter_test PRIVATE GTest::gtest_main LibXml2::LibXml2)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ntp_adapter_test PRIVATE plugins/common/systemd_unit.cc)
    target_sources(ntp_adapter_test PRIVATE plugins/common/udp_owner.cc plugins/common/process_descriptor.cc)
    target_sources(ntp_adapter_test PRIVATE plugins/ntp/src/linux/chrony_process.cc
      plugins/common/process_credentials.cc plugins/common/process_namespaces.cc
      plugins/common/process_cgroup.cc plugins/common/cgroup_identity.cc)
    target_link_libraries(ntp_adapter_test PRIVATE PkgConfig::DANG_SYSTEMD)
  endif()
  target_compile_options(ntp_adapter_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_native_adapter_contract COMMAND ntp_adapter_test)
  add_test(NAME rfc9249_plugin_discovery
    COMMAND plugin_loader_smoke_test $<TARGET_FILE:dangd_ntp_plugin>
      ietf-ntp ietf-ntp 2022-07-05)
  add_executable(ntp_plugin_contract_test tests/ntp_plugin_contract_test.cc)
  target_compile_features(ntp_plugin_contract_test PRIVATE cxx_std_20)
  target_include_directories(ntp_plugin_contract_test PRIVATE
    "${DANGD_INCLUDE_DIR}")
  target_link_libraries(ntp_plugin_contract_test PRIVATE "${CMAKE_DL_LIBS}")
  target_compile_options(ntp_plugin_contract_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_plugin_transaction_contract
    COMMAND ntp_plugin_contract_test $<TARGET_FILE:dangd_ntp_plugin>)
  # Same source/callbacks with test-only bootstrap; never installed or packaged.
  get_target_property(NTP_OWNER_SOURCES dangd_ntp_plugin SOURCES)
  get_target_property(NTP_OWNER_LINKS dangd_ntp_plugin LINK_LIBRARIES)
  add_library(ntp_plugin_owner_fixture MODULE ${NTP_OWNER_SOURCES} tests/ntp_plugin_owner_fixture.cc)
  target_compile_features(ntp_plugin_owner_fixture PRIVATE cxx_std_20)
  target_compile_definitions(ntp_plugin_owner_fixture PRIVATE DANG_NTP_TEST_OWNER=1)
  target_include_directories(ntp_plugin_owner_fixture PRIVATE "${DANGD_INCLUDE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_link_libraries(ntp_plugin_owner_fixture PRIVATE ${NTP_OWNER_LINKS})
  target_compile_options(ntp_plugin_owner_fixture PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  set_target_properties(ntp_plugin_owner_fixture PROPERTIES PREFIX "")
  add_executable(ntp_plugin_owner_test tests/ntp_plugin_owner_test.cc)
  target_compile_features(ntp_plugin_owner_test PRIVATE cxx_std_20)
  target_include_directories(ntp_plugin_owner_test PRIVATE "${DANGD_INCLUDE_DIR}")
  target_link_libraries(ntp_plugin_owner_test PRIVATE "${CMAKE_DL_LIBS}")
  target_compile_options(ntp_plugin_owner_test PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc9249_loaded_persistent_owner
    COMMAND ntp_plugin_owner_test $<TARGET_FILE:ntp_plugin_owner_fixture>)
  add_test(NAME rfc9249_owner_bootstrap_refusal
    COMMAND ntp_plugin_owner_test $<TARGET_FILE:ntp_plugin_owner_fixture> --missing-owner)
  add_test(NAME rfc9249_native_bootstrap_no_fallback
    COMMAND ntp_plugin_owner_test $<TARGET_FILE:ntp_plugin_owner_fixture> --bad-native-policy)
  set(DANG_NTP_DANGD_EXECUTABLE "${DANGD_ROOT}/build/dangd")
  set(DANG_NTP_WORKER_EXECUTABLE "${DANGD_ROOT}/build/dangd-plugin-worker")
  if(EXISTS "${DANG_NTP_DANGD_EXECUTABLE}" AND
     EXISTS "${DANG_NTP_WORKER_EXECUTABLE}")
    add_test(NAME rfc9249_dangd_startup_contract
      COMMAND "${DANG_NTP_DANGD_EXECUTABLE}"
        --model "${DANGD_ROOT}/dangd/examples/appliance.yang"
        --config "${DANGD_ROOT}/dangd/examples/config.xml"
        --search "${DANGD_ROOT}/dangd/models"
        --plugin $<TARGET_FILE:dangd_ntp_plugin>
        --plugin-worker "${DANG_NTP_WORKER_EXECUTABLE}"
        --no-default-superuser --check)
    if(TARGET dangd_system_plugin)
      add_test(NAME rfc9249_rfc7317_resource_conflict
        COMMAND "${CMAKE_COMMAND}"
          -DDANGD=${DANG_NTP_DANGD_EXECUTABLE}
          -DWORKER=${DANG_NTP_WORKER_EXECUTABLE}
          -DMODEL=${DANGD_ROOT}/dangd/examples/appliance.yang
          -DCONFIG=${DANGD_ROOT}/dangd/examples/config.xml
          -DSEARCH=${DANGD_ROOT}/dangd/models
          -DNTP_PLUGIN=$<TARGET_FILE:dangd_ntp_plugin>
          -DSYSTEM_PLUGIN=$<TARGET_FILE:dangd_system_plugin>
          -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_ntp_resource_conflict.cmake")
    endif()
  endif()

  find_program(DANG_YANGLINT_EXECUTABLE yanglint)
  if(DANG_YANGLINT_EXECUTABLE)
    add_test(NAME kea_ha_operational_schema
      COMMAND "${DANG_YANGLINT_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/kea/models/dang-kea-ha@2026-09-28.yang")
    add_test(NAME kea_instance_operational_schema
      COMMAND "${DANG_YANGLINT_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/kea/models/dang-kea-instance@2026-09-28.yang")
    add_test(NAME vpp_ownership_schema
      COMMAND "${DANG_YANGLINT_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/vpp/models/dang-vpp-interface-ownership@2026-09-06.yang")
    add_test(NAME vpp_interfaces_schema
      COMMAND "${DANG_YANGLINT_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/vpp/models/dang-vpp-interfaces@2026-09-07.yang")
    add_test(NAME rfc8431_schema_interoperability
      COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_rfc8431_yanglint.sh"
        "${DANG_YANGLINT_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/rib/models"
        "${DANGD_ROOT}/dangd/models")
    add_test(NAME rfc9249_schema_interoperability
      COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_rfc9249_yanglint.sh"
        "${DANG_YANGLINT_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ntp/models"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/system/models"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/rib/models"
        "${DANGD_ROOT}/dangd/models")
  endif()

  add_executable(rib_config_test
    tests/rib_config_test.cc
    plugins/rib/src/rib_config.cc
    plugins/rib/src/rib_rpc.cc
    plugins/rib/src/rib_persistence.cc
    plugins/rib/src/rib_mapping.cc
    plugins/rib/src/route_observer.cc
    plugins/rib/src/platform_executor.cc
    plugins/rib/src/linux/platform_linux.cc
    plugins/rib/src/freebsd/platform_freebsd.cc
    plugins/rib/src/freebsd/route_netlink.cc)
  target_compile_features(rib_config_test PRIVATE cxx_std_20)
  target_include_directories(rib_config_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(rib_config_test PRIVATE LibXml2::LibXml2 GTest::gtest_main
    nlohmann_json::nlohmann_json)
  target_compile_options(rib_config_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME rfc8431_configuration_planning COMMAND rib_config_test)

  add_executable(frr_schema_inventory_test
    tests/frr_schema_inventory_test.cc
    plugins/frr/src/schema_inventory.cc)
  target_compile_features(frr_schema_inventory_test PRIVATE cxx_std_20)
  target_include_directories(frr_schema_inventory_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(frr_schema_inventory_test PRIVATE
    LibXml2::LibXml2 GTest::gtest_main)
  target_compile_options(frr_schema_inventory_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME frr_installed_schema_inventory COMMAND frr_schema_inventory_test)

  add_executable(frr_mgmtd_wire_test
    tests/frr_mgmtd_wire_test.cc plugins/frr/src/mgmtd_wire.cc)
  target_compile_features(frr_mgmtd_wire_test PRIVATE cxx_std_20)
  target_include_directories(frr_mgmtd_wire_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(frr_mgmtd_wire_test PRIVATE GTest::gtest_main)
  target_compile_options(frr_mgmtd_wire_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME frr_mgmtd_native_wire_contract COMMAND frr_mgmtd_wire_test)

  add_executable(frr_mgmtd_transport_test
    tests/frr_mgmtd_transport_test.cc
    plugins/frr/src/mgmtd_transport.cc
    plugins/frr/src/mgmtd_wire.cc)
  target_compile_features(frr_mgmtd_transport_test PRIVATE cxx_std_20)
  target_include_directories(frr_mgmtd_transport_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(frr_mgmtd_transport_test PRIVATE
    GTest::gtest_main Threads::Threads)
  target_compile_options(frr_mgmtd_transport_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME frr_mgmtd_transport_contract COMMAND frr_mgmtd_transport_test)

  add_executable(frr_mgmtd_session_test
    tests/frr_mgmtd_session_test.cc
    plugins/frr/src/mgmtd_session.cc
    plugins/frr/src/mgmtd_transport.cc
    plugins/frr/src/mgmtd_wire.cc)
  target_compile_features(frr_mgmtd_session_test PRIVATE cxx_std_20)
  target_include_directories(frr_mgmtd_session_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(frr_mgmtd_session_test PRIVATE
    GTest::gtest_main Threads::Threads)
  target_compile_options(frr_mgmtd_session_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME frr_mgmtd_session_lifecycle COMMAND frr_mgmtd_session_test)

  add_executable(frr_transaction_test
    tests/frr_transaction_test.cc
    plugins/frr/src/frr_transaction.cc)
  target_compile_features(frr_transaction_test PRIVATE cxx_std_20)
  target_include_directories(frr_transaction_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(frr_transaction_test PRIVATE GTest::gtest_main)
  target_compile_options(frr_transaction_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME frr_disposable_validation_and_rollback
    COMMAND frr_transaction_test)

  add_executable(frr_config_test
    tests/frr_config_test.cc
    plugins/frr/src/frr_config.cc
    plugins/frr/src/frr_transaction.cc)
  target_compile_features(frr_config_test PRIVATE cxx_std_20)
  target_include_directories(frr_config_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(frr_config_test PRIVATE
    LibXml2::LibXml2 GTest::gtest_main)
  target_compile_options(frr_config_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME frr_snapshot_root_extraction COMMAND frr_config_test)

  add_executable(frr_operational_test
    tests/frr_operational_test.cc
    plugins/frr/src/frr_operational.cc)
  target_compile_features(frr_operational_test PRIVATE cxx_std_20)
  target_include_directories(frr_operational_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(frr_operational_test PRIVATE
    LibXml2::LibXml2 GTest::gtest_main)
  target_compile_options(frr_operational_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME frr_operational_augment_ownership COMMAND frr_operational_test)

  add_executable(frr_plugin_discovery_test tests/frr_plugin_discovery_test.cc)
  target_compile_features(frr_plugin_discovery_test PRIVATE cxx_std_20)
  target_include_directories(frr_plugin_discovery_test PRIVATE
    "${DANGD_INCLUDE_DIR}")
  target_link_libraries(frr_plugin_discovery_test PRIVATE "${CMAKE_DL_LIBS}")
  target_compile_options(frr_plugin_discovery_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME frr_abi_v8_plugin_discovery
    COMMAND frr_plugin_discovery_test $<TARGET_FILE:dangd_frr_plugin>)

  add_test(NAME native_packaging_contract
    COMMAND "${CMAKE_COMMAND}"
      -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
      -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/packaging_contract_test.cmake")

  if(DANG_FRR_NATIVE_TESTS)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      add_test(NAME frr_isolated_native_mutation
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_linux_native.sh"
          $<TARGET_FILE:frr-mgmtd-mutation-check>)
      add_test(NAME frr_isolated_native_notification
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_linux_notification.sh"
          $<TARGET_FILE:frr-mgmtd-session-check>)
      add_test(NAME frr_isolated_protocol_inventory
        COMMAND /bin/sh
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_protocol_inventory.sh"
          $<TARGET_FILE:frr-mgmtd-session-check>)
      set_tests_properties(frr_isolated_native_notification PROPERTIES
        SKIP_RETURN_CODE 77)
      set_tests_properties(frr_isolated_protocol_inventory PROPERTIES
        SKIP_RETURN_CODE 77)
      add_test(NAME frr_isolated_bfd_transaction
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_bfd_native.sh"
          $<TARGET_FILE:frr-mgmtd-mutation-check>
          $<TARGET_FILE:frr-mgmtd-session-check>)
      set_tests_properties(frr_isolated_bfd_transaction PROPERTIES
        SKIP_RETURN_CODE 77)
      add_test(NAME frr_isolated_rip_transactions
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_rip_native.sh"
          $<TARGET_FILE:frr-mgmtd-mutation-check>
          $<TARGET_FILE:frr-mgmtd-session-check>)
      set_tests_properties(frr_isolated_rip_transactions PROPERTIES
        SKIP_RETURN_CODE 77)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
      add_test(NAME frr_isolated_native_mutation
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_freebsd_native.sh"
          $<TARGET_FILE:frr-mgmtd-mutation-check>)
      add_test(NAME frr_isolated_protocol_inventory
        COMMAND /bin/sh
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_protocol_inventory.sh"
          $<TARGET_FILE:frr-mgmtd-session-check>)
      set_tests_properties(frr_isolated_protocol_inventory PROPERTIES
        SKIP_RETURN_CODE 77)
      add_test(NAME frr_isolated_bfd_transaction
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_bfd_native.sh"
          $<TARGET_FILE:frr-mgmtd-mutation-check>
          $<TARGET_FILE:frr-mgmtd-session-check>)
      set_tests_properties(frr_isolated_bfd_transaction PROPERTIES
        SKIP_RETURN_CODE 77)
      add_test(NAME frr_isolated_rip_transactions
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_frr_rip_native.sh"
          $<TARGET_FILE:frr-mgmtd-mutation-check>
          $<TARGET_FILE:frr-mgmtd-session-check>)
      set_tests_properties(frr_isolated_rip_transactions PROPERTIES
        SKIP_RETURN_CODE 77)
    endif()
  endif()

  add_executable(rib_native_test
    tests/rib_native_test.cc
    plugins/rib/src/rib_config.cc
    plugins/rib/src/route_observer.cc
    plugins/rib/src/platform_executor.cc
    plugins/rib/src/linux/platform_linux.cc
    plugins/rib/src/freebsd/platform_freebsd.cc
    plugins/rib/src/freebsd/route_netlink.cc)
  target_compile_features(rib_native_test PRIVATE cxx_std_20)
  target_include_directories(rib_native_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(rib_native_test PRIVATE LibXml2::LibXml2)
  target_compile_options(rib_native_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

  set(DANG_RIB_NETCONF_TEST_ARGUMENTS)
  if(DANG_RIB_NATIVE_TESTS)
    set(DANGD_RUNTIME_EXECUTABLE "${DANGD_ROOT}/build/dangd")
    set(DANGD_PLUGIN_WORKER_EXECUTABLE
      "${DANGD_ROOT}/build/dangd-plugin-worker")
    if(EXISTS "${DANGD_RUNTIME_EXECUTABLE}" AND
       EXISTS "${DANGD_PLUGIN_WORKER_EXECUTABLE}")
      list(APPEND DANG_RIB_NETCONF_TEST_ARGUMENTS
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_rfc8431_netconf.sh"
        "${DANGD_RUNTIME_EXECUTABLE}"
        "${DANGD_PLUGIN_WORKER_EXECUTABLE}"
        $<TARGET_FILE:dangd_ip_management_plugin>)
    else()
      message(STATUS
        "RFC 8431 native NETCONF test disabled: build dangd and "
        "dangd-plugin-worker under DANGD_ROOT first")
    endif()
  endif()
  if(DANG_RIB_NATIVE_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
      add_test(NAME rfc8431_linux_namespace_mutation
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_rfc8431_linux_native.sh"
        $<TARGET_FILE:rib_native_test> $<TARGET_FILE:rib_plugin_native_test>
        $<TARGET_FILE:dangd_rib_plugin>
        $<TARGET_FILE:rib_plugin_load_balance_native_test>
        ${DANG_RIB_NETCONF_TEST_ARGUMENTS})
  elseif(DANG_RIB_NATIVE_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
      add_test(NAME rfc8431_freebsd_vnet_mutation
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_rfc8431_freebsd_native.sh"
        $<TARGET_FILE:rib_native_test> $<TARGET_FILE:rib_plugin_native_test>
        $<TARGET_FILE:dangd_rib_plugin>
        $<TARGET_FILE:rib_plugin_load_balance_native_test>
        ${DANG_RIB_NETCONF_TEST_ARGUMENTS})
  endif()

  if(TARGET dangd_system_plugin)
    add_test(NAME system_plugin_discovery
      COMMAND plugin_loader_smoke_test $<TARGET_FILE:dangd_system_plugin>
        ietf-system ietf-system)
    add_executable(system_config_test
      tests/system_config_test.cc plugins/system/src/system_config.cc)
    target_compile_features(system_config_test PRIVATE cxx_std_20)
    target_include_directories(system_config_test PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(system_config_test PRIVATE
      LibXml2::LibXml2 ${DANG_CRYPT_LIBRARY})
    target_compile_options(system_config_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME system_configuration_translation COMMAND system_config_test)
    add_executable(system_platform_policy_test
      tests/system_platform_policy_test.cc
      plugins/system/src/platform.cc
      plugins/system/src/system_config.cc
      ${DANG_SYSTEM_PLATFORM_SOURCE})
    target_compile_features(system_platform_policy_test PRIVATE cxx_std_20)
    target_include_directories(system_platform_policy_test PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(system_platform_policy_test PRIVATE
      GTest::gtest_main LibXml2::LibXml2 ${DANG_CRYPT_LIBRARY}
      ${DANG_SYSTEM_PLATFORM_LIBRARIES})
    target_compile_options(system_platform_policy_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME system_platform_power_policy
      COMMAND system_platform_policy_test)
    add_executable(system_ntp_native_test
      tests/system_ntp_native_test.cc ${DANG_SYSTEM_PLATFORM_SOURCE})
    target_compile_features(system_ntp_native_test PRIVATE cxx_std_20)
    target_include_directories(system_ntp_native_test PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(system_ntp_native_test PRIVATE
      ${DANG_SYSTEM_PLATFORM_LIBRARIES})
    target_compile_options(system_ntp_native_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    if(DANG_SYSTEM_NATIVE_TESTS)
      if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME systemd_ntp_service_lifecycle
          COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_systemd_ntp_native.sh"
            $<TARGET_FILE:system_ntp_native_test>)
      else()
        add_test(NAME freebsd_ntp_service_lifecycle
          COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_freebsd_ntp_native.sh"
            $<TARGET_FILE:system_ntp_native_test>)
      endif()
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
      add_executable(freebsd_service_runner_test
        tests/freebsd_service_runner_test.cc
        plugins/system/src/freebsd/service_runner.cc)
      target_compile_features(freebsd_service_runner_test PRIVATE cxx_std_20)
      target_include_directories(freebsd_service_runner_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}")
      target_link_libraries(freebsd_service_runner_test PRIVATE
        GTest::gtest_main)
      target_compile_options(freebsd_service_runner_test PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
      add_test(NAME freebsd_service_process_status
        COMMAND freebsd_service_runner_test)
    endif()
    add_executable(system_plugin_integration_test
      tests/system_plugin_integration_test.cc)
    target_compile_features(system_plugin_integration_test PRIVATE cxx_std_20)
    target_include_directories(system_plugin_integration_test PRIVATE
      "${DANGD_INCLUDE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(system_plugin_integration_test PRIVATE
      "${CMAKE_DL_LIBS}" "${DANG_PAM_LIBRARY}")
    target_compile_options(system_plugin_integration_test PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()

  add_executable(kea_plugin_integration_test
    tests/kea_plugin_integration_test.cc plugins/kea/src/kea_adapter.cc)
  target_compile_features(kea_plugin_integration_test PRIVATE cxx_std_20)
  target_include_directories(kea_plugin_integration_test PRIVATE
    "${DANGD_INCLUDE_DIR}" plugins/kea/src)
  target_link_libraries(kea_plugin_integration_test PRIVATE
    "${CMAKE_DL_LIBS}" LibXml2::LibXml2 nlohmann_json::nlohmann_json)
  target_compile_options(kea_plugin_integration_test PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  add_test(NAME kea_noop_transaction
    COMMAND kea_plugin_integration_test
      $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before.xml")
  set_tests_properties(kea_noop_transaction PROPERTIES ENVIRONMENT
    "DANG_KEA_DHCP4_SOCKET=/var/run/kea/kea4-ctrl-socket;DANG_KEA_DHCP6_SOCKET=/var/run/kea/kea6-ctrl-socket;DANG_KEA_TEST_TRANSPORT_FREE_SEED=1")
  add_test(NAME kea_prepared_reconciliation_mismatch
    COMMAND kea_plugin_integration_test $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-proposed.xml")
  set_tests_properties(kea_prepared_reconciliation_mismatch PROPERTIES
    ENVIRONMENT
      "DANG_KEA_DHCP4_SOCKET=/var/run/kea/kea4-ctrl-socket;DANG_KEA_DHCP6_SOCKET=/var/run/kea/kea6-ctrl-socket;DANG_KEA_EXPECT_PREPARED_MISMATCH=1;DANG_KEA_TEST_TRANSPORT_FREE_SEED=1")
  add_test(NAME kea_unapplied_reconciliation_rejected
    COMMAND kea_plugin_integration_test $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-proposed.xml")
  set_tests_properties(kea_unapplied_reconciliation_rejected PROPERTIES
    ENVIRONMENT
      "DANG_KEA_DHCP4_SOCKET=/var/run/kea/kea4-ctrl-socket;DANG_KEA_DHCP6_SOCKET=/var/run/kea/kea6-ctrl-socket;DANG_KEA_EXPECT_UNAPPLIED_RECONCILE=1;DANG_KEA_TEST_TRANSPORT_FREE_SEED=1")
  add_test(NAME kea_ipv4_only_noop_transaction
    COMMAND kea_plugin_integration_test $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before4-only.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before4-only.xml")
  set_tests_properties(kea_ipv4_only_noop_transaction PROPERTIES ENVIRONMENT
    "DANG_KEA_DHCP4_SOCKET=/var/run/kea/kea4-ctrl-socket;DANG_KEA_TEST_TRANSPORT_FREE_SEED=1")
  add_test(NAME kea_ipv6_only_noop_transaction
    COMMAND kea_plugin_integration_test $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before6-only.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before6-only.xml")
  set_tests_properties(kea_ipv6_only_noop_transaction PROPERTIES ENVIRONMENT
    "DANG_KEA_DHCP6_SOCKET=/var/run/kea/kea6-ctrl-socket;DANG_KEA_TEST_TRANSPORT_FREE_SEED=1")
  add_test(NAME kea_disabled_family_configuration_rejected
    COMMAND kea_plugin_integration_test $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-proposed.xml")
  set_tests_properties(kea_disabled_family_configuration_rejected PROPERTIES
    ENVIRONMENT
      "DANG_KEA_DHCP4_SOCKET=/var/run/kea/kea4-ctrl-socket;DANG_KEA_EXPECT_DISABLED_MODULE=kea-dhcp6-server")
  add_test(NAME kea_empty_target_inventory_rejected
    COMMAND "${CMAKE_COMMAND}" -E env
      --unset=DANG_KEA_DHCP4_SOCKET --unset=DANG_KEA_DHCP6_SOCKET
      DANG_KEA_EXPECT_INVENTORY_ERROR=at\ least\ one
      $<TARGET_FILE:kea_plugin_integration_test>
      $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-proposed.xml")
  add_test(NAME kea_empty_target_endpoint_rejected
    COMMAND "${CMAKE_COMMAND}" -E env --unset=DANG_KEA_DHCP6_SOCKET
      DANG_KEA_DHCP4_SOCKET=
      DANG_KEA_EXPECT_INVENTORY_ERROR=is\ present\ but\ does\ not\ name
      $<TARGET_FILE:kea_plugin_integration_test>
      $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before4-only.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-proposed4-only.xml")
  add_test(NAME kea_invalid_instance_identity_rejected
    COMMAND "${CMAKE_COMMAND}" -E env --unset=DANG_KEA_DHCP6_SOCKET
      DANG_KEA_DHCP4_SOCKET=/var/run/kea/kea4-ctrl-socket
      DANG_KEA_INSTANCE_ID=invalid/instance
      DANG_KEA_EXPECT_INVENTORY_ERROR=DANG_KEA_INSTANCE_ID
      $<TARGET_FILE:kea_plugin_integration_test>
      $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-before4-only.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-proposed4-only.xml")
  add_test(NAME kea_ha_member_noop_translation
    COMMAND kea_plugin_integration_test $<TARGET_FILE:dangd_kea_plugin>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-proposed-ha.xml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/kea-proposed-ha.xml")
  set_tests_properties(kea_ha_member_noop_translation PROPERTIES ENVIRONMENT
    "DANG_KEA_DHCP4_SOCKET=/var/run/kea/kea4-ctrl-socket;DANG_KEA_DHCP6_SOCKET=/var/run/kea/kea6-ctrl-socket;DANG_KEA_TEST_TRANSPORT_FREE_SEED=1")
endif()

include(GNUInstallDirs)
install(TARGETS dangd_example_external_plugin
  LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/dangd/plugins"
  COMPONENT example)
install(TARGETS dangd_kea_plugin
  LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/dangd/plugins"
  COMPONENT kea)
install(TARGETS dangd_ip_management_plugin
  LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/dangd/plugins"
  COMPONENT ip-management)
install(TARGETS dangd_frr_plugin
  LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/dangd/plugins"
  COMPONENT frr)
install(FILES packaging/resource-domains/routing
  DESTINATION "${CMAKE_INSTALL_DATADIR}/dangd/resource-domains"
  COMPONENT frr)
install(FILES packaging/resource-domains/routing
  DESTINATION "${CMAKE_INSTALL_DATADIR}/dangd/resource-domains"
  COMPONENT rib)
install(FILES packaging/resource-domains/ntp
  DESTINATION "${CMAKE_INSTALL_DATADIR}/dangd/resource-domains"
  COMPONENT system)
install(FILES plugins/example/models/dang-plugins-example.yang
  DESTINATION "${CMAKE_INSTALL_DATADIR}/yang/modules"
  COMPONENT example)
install(FILES plugins/example/README.md
  DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/dangd-plugins"
  RENAME EXAMPLE.md COMPONENT example)
install(FILES
  plugins/kea/models/kea-types@2025-06-25.yang
  plugins/kea/models/kea-dhcp-types@2026-06-24.yang
  plugins/kea/models/kea-dhcp4-server@2026-06-24.yang
  plugins/kea/models/kea-dhcp6-server@2026-06-24.yang
  plugins/kea/models/dang-kea-ha@2026-09-28.yang
  plugins/kea/models/dang-kea-instance@2026-09-28.yang
  DESTINATION "${CMAKE_INSTALL_DATADIR}/yang/modules"
  COMPONENT kea)
install(FILES
  plugins/system/models/ietf-system@2014-08-06.yang
  plugins/system/models/iana-crypt-hash@2014-08-06.yang
  DESTINATION "${CMAKE_INSTALL_DATADIR}/yang/modules"
  COMPONENT system)
install(FILES
  plugins/rib/models/ietf-i2rs-rib@2018-09-13.yang
  plugins/rib/models/ietf-interfaces@2018-02-20.yang
  DESTINATION "${CMAKE_INSTALL_DATADIR}/yang/modules"
  COMPONENT rib)
install(FILES
  plugins/rib/models/ietf-interfaces@2018-02-20.yang
  plugins/ip_management/models/ietf-ip@2018-02-22.yang
  DESTINATION "${CMAKE_INSTALL_DATADIR}/yang/modules"
  COMPONENT ip-management)
install(FILES plugins/ip_management/README.md
  DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/dangd-plugins"
  RENAME IP-MANAGEMENT.md COMPONENT ip-management)
if(TARGET dangd_rib_plugin)
  install(TARGETS dangd_rib_plugin
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/dangd/plugins"
    COMPONENT rib)
endif()
install(FILES LICENSE README.md CHANGELOG.md PACKAGING.md
  DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/dangd-plugins"
  COMPONENT docs)
install(FILES plugins/kea/README.md
  DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/dangd-plugins"
  RENAME KEA.md COMPONENT kea)
install(FILES plugins/system/README.md
  DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/dangd-plugins"
  RENAME SYSTEM.md COMPONENT system)
install(FILES plugins/rib/README.md
  DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/dangd-plugins"
  RENAME RIB.md COMPONENT rib)
install(FILES plugins/frr/README.md
  DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/dangd-plugins"
  RENAME FRR.md COMPONENT frr)
if(TARGET dangd_system_plugin)
  install(TARGETS dangd_system_plugin
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/dangd/plugins"
    COMPONENT system)
  install(TARGETS pam_dangd
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/security"
    COMPONENT pam)
  install(FILES pam/README.md
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/dangd-plugins"
    RENAME PAM.md COMPONENT pam)
endif()

include(packaging/Packaging.cmake)
