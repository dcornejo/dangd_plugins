// Copyright 2026 David Cornejo
// SPDX-License-Identifier: Apache-2.0
/** @file Harmless foreground child verifying the sanitized launch boundary. */
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__FreeBSD__)
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/jail.h>
#include <sys/uio.h>
#endif
#include <cstdlib>
#include <cstring>
int main(int argc, char** argv) {
  if ((argc != 2 && argc != 3) || argv[1][0] != '/' ||
      (argc == 3 && std::strcmp(argv[2], "--ignore-term") != 0 &&
       std::strcmp(argv[2], "--clock-jail") != 0)) return 2;
  if (std::getenv("DANG_LAUNCH_SECRET") || std::getenv("PATH")) return 3;
  // Include a deliberately inherited high fd in the check, not just 3/4.
  for (int fd = 3; fd < 512; ++fd)
    if (fcntl(fd, F_GETFD) >= 0) return 4;
  struct stat expected{};
  if (stat("/dev/null", &expected) < 0) return 5;
  for (int fd = 0; fd < 3; ++fd) {
    struct stat observed{};
    if (fstat(fd, &observed) < 0 || observed.st_dev != expected.st_dev ||
        observed.st_ino != expected.st_ino) return 6;
  }
  sigset_t mask;
  struct sigaction action{};
  if (sigprocmask(SIG_BLOCK, nullptr, &mask) < 0 || sigismember(&mask, SIGTERM) ||
      sigaction(SIGTERM, nullptr, &action) < 0 || action.sa_handler != SIG_DFL)
    return 7;
  char cwd[8];
  if (!getcwd(cwd, sizeof(cwd)) || std::strcmp(cwd, "/") != 0) return 8;
  // Only this explicit test mode ignores termination, after checking the
  // launcher's default signal policy. The parent must retain/recover its fd.
  if (argc == 3 && std::strcmp(argv[2], "--ignore-term") == 0 &&
      signal(SIGTERM, SIG_IGN) == SIG_ERR) return 11;
  if (argc == 3 && std::strcmp(argv[2], "--clock-jail") == 0) {
#if defined(__FreeBSD__)
    int jailed = 0;
    std::size_t length = sizeof(jailed);
    if (sysctlbyname("security.jail.jailed", &jailed, &length, nullptr, 0) < 0 ||
        jailed != 1)
      return 12;
#else
    return 12;
#endif
  }
  const int ready = open(argv[1], O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (ready < 0) return 9;
  if (write(ready, "ready", 5) != 5) return 10;
  close(ready);
  for (;;) pause();
}
