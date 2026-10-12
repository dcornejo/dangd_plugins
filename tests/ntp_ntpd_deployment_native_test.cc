// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Explicit privileged base-ntpd file preflight; never executes ntpd.
 * Supply a previously created root-owned dedicated scratch directory. This
 * test performs only file opens, stat/ownership checks and descriptor closes.
 * It does not install configuration, create PID/drift files, launch a service,
 * change a clock, or establish a clock-confinement/production readiness claim.
 */
#include "plugins/ntp/src/freebsd/ntpd_deployment.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <iostream>

int main(int argc, char** argv) {
  if (argc != 2 || geteuid() != 0) {
    std::cerr << "requires root and one dedicated validation directory\n";
    return 2;
  }
  dang::ntp::NtpdDeployment deployment;
  std::string error;
  if (!dang::ntp::PrepareNtpdDeployment("/usr/sbin/ntpd", argv[1], 0, true,
                                       &deployment, &error)) {
    std::cerr << error << '\n';
    return 1;
  }
  struct stat binary{};
  const int executable_flags = fcntl(deployment.executable, F_GETFD);
  const int directory_flags = fcntl(deployment.directory, F_GETFD);
  if (fstat(deployment.executable, &binary) < 0 || binary.st_uid != 0 ||
      executable_flags < 0 || directory_flags < 0 ||
      !(executable_flags & FD_CLOEXEC) || !(directory_flags & FD_CLOEXEC) ||
      deployment.arguments.size() != 8 || deployment.arguments[1] != "-n")
    return 1;
  std::cout << "PASS: root-owned base ntpd image and deployment descriptors retained\n"
               "PASS: fixed foreground/configuration/PID/drift argv prepared\n"
               "No daemon executed; clock confinement and live activation untested\n";
  return 0;
}
