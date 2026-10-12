<!-- Copyright 2026 David Cornejo -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# RFC 9249 validation checkpoint

## 2026-10-12: translation and wrapper regression

Local CTest: 46/46 groups passed at commit 511ad24, including 13 RFC 9249
groups. These are portable/contract tests, not production deployment evidence.

On Linux lab VM 6101 (`dang-lnx-1`, 10.10.12.11), copied only the relevant
sources into `/tmp/dang-ntp-validation-DLs4nw`. Compiled with the installed
C++ compiler using C++20 and `-Wall -Wextra -Wpedantic -Wconversion -Wshadow`.
No source checkout, time-service configuration or daemon was modified.

- `ntp_ntpd_config_test`: 6/6 tests passed. This compiles the actual FreeBSD
  adapter on Linux and verifies exact unicast translation, unsupported-intent
  refusals, output clearing, injection/secret handling and closed native gates.
  It does not prove compilation or daemon behavior on FreeBSD.
- `ntp_chrony_preflight_test`: 5/5 tests passed, including fixed disposable
  runtime paths and repeated infrastructure-directive refusal. This is text
  policy evidence, not another live chronyd activation/rollback run.

FreeBSD lab VM 6201 (`dang-bsd-1`, 10.10.12.12) reports FreeBSD 16.0-CURRENT
and base ntpd 4.2.8p18-a. Test sources were copied to
`/tmp/dang-ntp-validation-Egu4sg`, but the compiler remained in `biord` disk
wait. The initial build did not complete.
Its existing `/home/dave/src/dang_plugins` checkout was not modified.

### Follow-up after recovery

The guest eventually shut down after the graceful reboot task had timed out.
The scoped API start task completed with `OK`, and the guest returned with a
fresh uptime. Host sampled I/O pressure dropped near zero without any host
reboot, force reset or storage configuration changes. This does not establish
the underlying cause or guarantee the storage problem cannot recur.

The first completed FreeBSD compilation exposed missing explicit socket/IPv6
headers in `ntpd_config.cc`; Linux/macOS transitive headers had masked it.
Added `<sys/socket.h>` and `<netinet/in.h>`, then rebuilt with C++20 and the
warning flags above (GoogleTest headers marked as system headers).

- FreeBSD: `ntp_ntpd_config_test` 6/6 and `ntp_chrony_preflight_test` 5/5 passed.
- Linux: rebuilt the corrected translator; the same 6+5 tests passed.
- Local: rebuilt corrected translator/plugin; all 13 RFC 9249 CTest groups
  passed. The prior full local suite remains 46/46; only this RFC subset was
  rerun for the include fix.

These are now native compiler/test results on both operating systems. No
ntpd/chronyd activation, time-service configuration or live-daemon rollback
was performed by this follow-up; those deployment gates remain open.

## Infrastructure boundary

With explicit approval, a narrow Proxmox INPUT exception now allows only
established/related replies from the lab management subnet on vmbr3. The
existing block on new guest-to-host connections and all FORWARD/NAT rules
were preserved. Host-to-FreeBSD ping/verified-key SSH succeeded; a new
Linux-guest-to-host ping still failed. Persistent interface hooks were parsed,
but host reboot/network reload behavior was deliberately not exercised.

Both guest compilers experienced disk waits. Proxmox reported approximately
78% full I/O pressure, a large queued read backlog and seconds-long sampled
storage waits despite `zpool status -x` reporting healthy pools. Kernel logs
also contain earlier blocked ZFS txg/zvol workers; these observations suggest
host storage latency, but do not identify a faulty disk or establish a cause.

The operator-approved graceful reboot of VM 6201 was submitted once through
the scoped API token. Task completed with `VM quit/powerdown failed`; it is
not proof of a successful reboot. The later observed shutdown and successful
start are recorded separately above. No force reset, Proxmox reboot or storage
setting change was performed. Linux tests subsequently finished successfully.
Scratch sources/binaries remain for inspection/retest. Native FreeBSD daemon
syntax, activation, rollback and operational readback remain unvalidated.
