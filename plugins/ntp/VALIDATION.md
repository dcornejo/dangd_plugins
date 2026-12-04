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

## 2026-10-12: service-bracketed ntpd compensation

Added `NtpdTransaction` over the shared `TimeService` contract and existing
POSIX ManagedFile primitive. Tests use disposable files and injected lifecycle
outcomes, never the host's actual ntpd/chronyd process or clock.

- Local full CTest: 47/47 groups passed, including 14 RFC 9249 groups.
- Linux VM 6101: new ntpd transaction tests 12/12 passed; existing chrony
  transaction tests 8/8 passed. The refactored Linux adapter/action sources
  also passed a strict-warning native syntax-only compile.
- FreeBSD VM 6201: new ntpd transaction tests 12/12 and existing chrony
  transaction tests 8/8 passed with native compiler and real filesystem calls.

An initial metadata assertion incorrectly assumed newly created files inherit
the process's effective group; macOS/FreeBSD can inherit the parent directory
group. The corrected test compares rollback metadata to the captured original
stat values, verifying preservation rather than enforcing a platform-specific
creation policy. The implementation correctly preserved that original group.

Ordering, partial service-state changes on failure, outside-edit refusal,
removal, absent-file restoration, post-rename fsync failure, retained recovery
state and retry were tested. Shared chrony behavior remains intact. This is
native filesystem/transaction evidence with injected services, not ntpd
service-control, ABI action integration, live daemon rollback or crash recovery.

## 2026-10-12: pinned process exit acknowledgement

The shared common helper uses Linux pidfd_send_signal or FreeBSD pdkill with
retained descriptors, not numeric-PID signaling or a service CLI. These tests
launch only disposable child processes; none launch ntpd or adjust a clock.

- Local full CTest: 48/48 groups passed. The three rejection-policy tests
  compile the unsupported-platform fail-closed implementation on macOS.
- Linux VM 6101: native child-process tests 5/5 and policy tests 3/3 passed.
- FreeBSD VM 6201: native child-process tests 5/5 and policy tests 3/3 passed.

Coverage includes live/exit observation, acknowledged SIGTERM, idempotent
already-exited stop, invalid descriptors (including ordinary/closed files),
invalid deadlines before mutation, Linux proc-directory descriptor refusal
before both SIGTERM/SIGKILL, and observation without closing/killing
the process. A child ignoring SIGTERM remained alive after a bounded 50-ms
timeout; explicit force cleanup targeted only that fixture-owned descriptor.
Native test cleanup acknowledged exit and reaped owned children.

This is native process-exit evidence, not daemon readiness, process/configuration
identity, service adoption, ntpd launch, live NTP or ABI integration evidence.
The helper is not yet wired into the production FreeBSD adapter. An initial
Proxmox SSH interruption cleared on an outside-sandbox retry; tests then
completed normally, with no VM/network/storage changes in this checkpoint.

## 2026-10-12: pinned executable startup

Added shared startup from an already-open ELF descriptor with atomic native
process references: clone3/CLONE_PIDFD on Linux, pdfork on FreeBSD. The harness
starts only `process_launch_fixture`, not ntpd/chronyd or a shell. A fixture
readiness marker in a private temporary directory independently confirms that
the launched application has checked its environment/fds/signals/cwd; this
marker is a test facility, not a production readiness protocol.

- Local full CTest: 49/49 groups passed (including three launch policy tests).
- Linux VM 6101: native launch tests 7/7 and launch policy tests 3/3 passed.
- FreeBSD VM 6201: native launch tests 7/7 and policy tests 3/3 passed.

Tests verified explicit stop after exec, borrowed executable ownership,
empty environment, no inherited application descriptors (including a high
non-CLOEXEC fd), /dev/null streams, root cwd, reset ignored/blocked SIGTERM,
and startup with another allocating parent thread. Ignored parent SIGCHLD
does not prevent launch, avoiding reliance on a non-contract dangd policy.
Malformed ELF execution reports errno without secret arguments and retains
the created child handle. Scripts/set-ID images, invalid argument vectors,
occupied output references and invalid deadlines are rejected before launch.

These tests do not validate ntpd configuration acceptance, process deployment
identity, network/NTP readiness, privilege or jail policy, worker-crash recovery,
daemon adoption or transaction/ABI integration. Execution alone is not an
acknowledged active TimeService. No host time service, clock, network, VM or
storage configuration was changed by this checkpoint.

## 2026-10-12: local NTP readiness protocol

All 50 local CTest groups pass. The five new fake-responder tests also pass
on Linux VM 6101 and FreeBSD VM 6201, compiled with the project warning flags
from the copied sources in the existing `/tmp/dang-ntp-validation-*` scratch
directories. IPv4 and IPv6 loopback exchanges succeed, unsynchronized replies
remain distinct from transport readiness, and nine malformed-response variants
fail closed. Silent endpoints respect the deadline; remote/named endpoints,
invalid ports, deadlines and null results are refused before network I/O.

This is protocol-helper evidence, not live ntpd/chronyd activation or NMDA
readback evidence. Production service/ABI integration and process/configuration
ownership checks remain necessary; no real daemon or clock was changed.

## 2026-10-12: readiness-aware service transaction

All 51 local CTest groups pass after rebuilding the development NTP module.
Eight new service-composition tests also compile with the project warning flags
and pass on Linux VM 6101 and FreeBSD VM 6201 in their existing scratch trees.
Injected lifecycles and probes exercise activity without readiness, observed
stop, unsynchronized replies, start/probe failures, state mismatches and exit
during a probe. Real disposable files exercise activation-failure restoration
and pending recovery when restoration readiness fails, followed by an explicit
successful rollback retry.

No real ntpd/chronyd, host clock or service configuration was changed. This
verifies composition and compensation, not native deployment/process ownership,
exclusive endpoint binding, live service activation, production ABI wiring,
durable crash recovery or NMDA operational state.

## 2026-10-12: owned foreground process lifecycle

All 51 local CTest groups pass after rebuilding the development NTP module.
The native-only owned-process suite compiles with the project warning flags
and passes all seven tests on Linux VM 6101 and FreeBSD VM 6201, using the
existing scratch trees and a rebuilt harmless foreground fixture. Start/stop
and descriptor-based reap permit explicit restart; failed exec and unexpected
exit require recovery before another launch. Live release/adoption are refused,
destruction preserves the live reference, ignored SIGCHLD permits exited-child
cleanup, and a child ignoring SIGTERM times out without implicit force/relaunch.
The test owner explicitly kills that disposable child, then confirms release.

These are native lifecycle tests, not live NTP activation or configuration
acceptance tests. No time daemon, clock, normal service or network configuration
was changed. Endpoint/deployment trust, confinement and production ABI wiring
remain unvalidated. The native-only suite is not part of macOS CTest totals.

## 2026-10-12: deployment preflight and path hardening

All 52 local CTest groups pass, including seven new ntpd filesystem tests and
the expanded seven-test chrony deployment suite. Scratch tests cover retained
image identity despite pathname replacement, exact foreground argv, symlinks,
unsafe permissions/hardlinks, special files, invalid paths and output reuse.
Set-ID rejection is exercised only where the filesystem preserves that mode;
the macOS sandbox strips the requested set-ID bit. No test binary is executed.

An earlier seven-test ntpd revision passed on both native hosts. Linux later
passed the updated ntpd suite before its connection dropped; the subsequent
chrony suite did not complete. The final writable-leaf/trailing-slash hardening
and chrony embedded-NUL regression are locally verified but await final native
reruns. Proxmox read-only checks then reported VMs 6101 and 6201 stopped; they
were not restarted. Do not treat the earlier native runs as final-tree evidence.

Read-only FreeBSD manual/help inspection identified base ntpd 4.2.8p18 and
confirmed -n foreground, -c config, -p PID, -f drift and -x slew. Help exits
without daemon activation. No actual NTP configuration was loaded or clock
changed. Production activation stays closed pending trusted invocation,
endpoint ownership, clock confinement and live transaction validation.

## 2026-10-12: final deployment reruns and actual base-image preflight

The operator authorized starting VMs 6101 and 6201; both scoped Proxmox start
tasks returned OK. Both guests are reachable with verified-key SSH. Linux's
previous temporary test tree was removed at boot, so final sources were copied
to `/tmp/dang-ntp-final-XSRGpe` (Linux) and `/tmp/dang-ntp-final-KmAokF`
(FreeBSD). All seven ntpd deployment tests and all seven chrony deployment
tests compile with the project warning flags and pass on each platform,
including final writable-leaf/trailing-slash and embedded-NUL hardening. This
supersedes the native-validation limitation in the previous checkpoint.
The full local build and all 52 CTest groups also pass.

An explicit privileged native preflight executable is added for FreeBSD,
outside ordinary CTest. It validates actual root-owned `/usr/sbin/ntpd` and
`/tmp/dang-ntpd-native-uTzjiW`, retains CLOEXEC image/directory descriptors and
prepares exact foreground argv. The real-image check passes; no daemon executes
and no configuration, PID or drift file is installed. The dedicated root-owned
scratch directory remains empty for inspection.
The harness also rejects non-root execution (exit 2) and a broad writable
`/tmp` deployment root (exit 1), without launching a daemon.
VM starts and scratch-directory
creation are the only infrastructure mutations; normal time services/clocks,
network interfaces, Proxmox settings and other VMs are untouched.

Clock confinement, endpoint ownership and live activation/rollback still need
separate validation. A filesystem trust check cannot supply those guarantees.

## 2026-10-12: descriptor-based clock-denied jail launch

The full local build and all 52 CTest groups pass. Linux VM 6101 and FreeBSD
VM 6201 each compile/run 18 native regression tests: seven pinned launches,
four portable launch-policy tests and seven owned lifecycle tests, using the
fresh scratch directories recorded above. Default unconfined behavior and
unsupported/invalid clock-jail refusal remain tested.

An explicit root-only FreeBSD harness creates a temporary persistent jail
through native jail_set with IP4/IP6 disabled and filesystem root `/`. The
launcher gets a non-owning retained jail descriptor, checks both clock grants,
attaches via jail_attach_jd, checks the retained object's permissions again,
and closes that authority before exec. The harmless fixture attests jailed
state, stops and is reaped. Each positive clock grant is then enabled only in
the empty owned jail and correctly refused before fork. The jail is explicitly
removed and a subsequent read-only jls lists none. No time daemon or
clock-setting syscall is used; this is not filesystem/endpoint confinement.

Native testing identified two API details now reflected in the implementation:
jail_set Boolean options use presence/negative names rather than integer zero;
jail_get self-name lookup cannot provide the post-attach check. Retaining the
jail descriptor addresses the second issue and avoids jail-ID reuse between
checks/attachment. Older kernels without these descriptor APIs fail closed.
An external privileged owner can still change permissions later and must keep
both clock grants denied throughout the child's lifetime. Actual ntpd isolated
endpoint readiness, live transactions and production activation remain untested.

## 2026-10-12: live base ntpd transaction in private VNET

The explicit FreeBSD harness compiles with project warning flags and passes
against actual base ntpd 4.2.8p18-a on VM 6201. It creates its own clock-denied
VNET jail with no NIC/LAN/default route, verifies only lo0 exists, and uses
ioctls to configure that jail's loopback. A test-only config envelope restricts
ntpd to 127.0.0.1; readiness helpers attach to the same retained jail object.
Only root-owned scratch config/PID/drift/helper files are created. The jail
shares filesystem root for base binaries/libraries, so is not a full sandbox.
ntpd writes guest syslog and logs attempted ntp_adjtime calls as permission-denied.

Recorded final results:

- Actual NTP response: leap=3, wire stratum=0, synchronized=false (INIT).
- Translator-validated loopback server addition: real stop/install/start passes.
- Rollback restores original bytes, 0640 mode/root owner and endpoint readiness.
- Injected post-start readiness failure compensates actual process/file changes.
- Failed restoration readiness retains pending recovery; explicit retry succeeds.
- Config removal remains stopped; rollback restores image/activity/readiness.
- Owned daemon/helpers stop and reap; jail removal succeeds and jls lists none.

The first run exposed base ntpd's INIT encoding, refused by the original
stratum-zero policy. The revised probe accepts only LI=3/stratum=0/refid=INIT
as endpoint responsiveness, never usable time. RATE/DENY/RSTR/unknown codes,
wrong LI and malformed INIT still fail closed. All 52 local groups pass;
five expanded readiness tests on each Linux/FreeBSD host cover seventeen
malformed/rejection variants alongside valid unsynchronized INIT. Native
sources/binaries remain in the scratch trees for retest; owned live-test files
and jail were cleaned. Management interfaces and normal time services were
not modified; both clock grants stayed denied throughout real daemon execution.

This is FreeBSD IPv4 isolated process/file/readiness evidence, not production
ABI loading, Linux/IPv6 live activation, synchronization/accuracy, actual daemon
semantic/NMDA readback, full model support or durable crash recovery.

## 2026-10-12: ordered NativeAdapter bridge and chrony binding hardening

The full local build and all 53 CTest groups pass. Five new ntpd action tests
exercise skipped/replayed stages, frozen rendered images/plan, exact checkpoint
address ownership, reverse/idempotent rollback, partial failure recovery,
no-mutation failed-capture undo, removal and the closed operational gate.
Construction rejects null lifecycle and embedded-NUL path/prefix inputs.
Serialization is now explicit in predecessor edges of the existing generic
plugin dependency graph. The action suite checks these edges: neither native
adapter may depend on dangd preserving enumeration order for independent deltas.
Existing chrony action tests now additionally refuse changed proposal images
after capture and copied rollback checkpoints; retained/temporary key comparison
buffers are wiped. Its failed Capture now has a recognized no-mutation undo.

The combined ten-test action/adapter regression executable passes on Linux
VM 6101 and FreeBSD VM 6201 with project warning flags and real scratch files.
These standalone tests explicitly link the FreeBSD selection translation unit
on both hosts and inject lifecycle outcomes; they do not retest Linux systemd
or loaded-plugin deployment selection. The tests are platform-independent
contract evidence for ntpd/chrony action composition, not live Linux services.

The explicit FreeBSD VNET live suite now also drives actual ntpd through
CreateNtpdActionAdapter, rejects a copied checkpoint, undoes in reverse order
and confirms transaction-adapter release does not stop the externally owned
deployment. Earlier live compensation/removal tests continue to pass; owned
daemon/helpers/jail are stopped/reaped/removed and read-only jls lists none.

This tests the NativeAdapter action contract, not ABI/NETCONF-loaded module
integration. The ordinary platform factory remains closed pending registered
deployment lifetime/endpoint selection; daemon authority must persist beyond
one prepared transaction. OperationalXml remains fail-closed rather than
fabricating a configuration mirror. Native semantic/NMDA queries and production
activation are still unfinished; no dangd source/host contract changes occur.

## 2026-10-12: deployment-owned prepared leases

All 53 local CTest groups pass. The ordered-action target now includes five
additional controller tests covering exclusive leases, early completion,
completed service lifetime, unused/no-op release, abandoned native file changes,
blocked observation/shutdown/new work, failed recovery and explicit retry,
failed capture, partial rollback and invalid policy. Ten combined controller/
action tests also refuse completion after a failed rollback of fully applied
changes, preserving the same before-image for explicit compensation retry. The
tests pass with project warning flags on Linux VM 6101 and FreeBSD
VM 6201. These explicitly link the FreeBSD adapter selection and inject
lifecycles; they are not Linux production service or loaded-ABI evidence.

The context retains its supplied service and stable checkpoint storage beyond
prepared release; callers must separately retain borrowed native dependencies.
Production registration/bootstrap, module unload protection, durable crash
recovery and actual semantic/NMDA readback are not implemented. Ordinary
platform selection stays closed; no dangd-specific awareness is introduced.

The explicit FreeBSD private-VNET live suite additionally completes/accepts
one real native change and releases its lease without stopping ntpd. A later
abandoned attempted change retains recovery, blocks preparation/observation/
shutdown, then explicit recovery restores the accepted native image and active
readiness. Explicit context shutdown succeeds; owned daemon/helpers are reaped,
the private jail removed and read-only jls lists none. Clock grants stayed
denied and management interfaces/normal services were unchanged. This is
controller/lifecycle evidence, not production ABI or semantic/NMDA readback.

## 2026-10-12: native resource anchors and completion-boundary audit

All 53 local groups pass. The standalone controller/action suite now contains
twelve tests on each Linux/FreeBSD host: seven controller and five action tests.
New tests verify a strong dependency anchor survives caller/context release
while a completed lease exists, lifecycle destruction precedes dependency
destruction, and simultaneous preparations issue exactly one exclusive lease
without native mutation. The anchor is storage ownership, not shutdown/unload
safety; no production time daemon is started by these injected tests.

Source inspection found that ABI v1–9 release cannot report a terminal outcome.
PluginManager::Apply releases preparations before returning accepted state;
PluginWorkerCoordinator::Apply commits its planner and uses Abort to release
workers before the core finishes persistence. Thus loaded registration cannot
safely infer Complete from release or all successful actions. A generic
terminal-outcome/retained-recovery contract remains required and is recorded
in the core TODO/developer guide. No host runtime source or ABI change is made
at this checkpoint.

The expanded FreeBSD live VNET suite passes with one shared dependency bundle
holding executable/directory descriptors, owned process/jail records, lifecycle
and probe state. The setup caller releases its strong owner after registration
with the context; real completion/release, abandoned recovery and observed
shutdown still succeed. Exact processes/helpers are reaped and the jail removed;
jls lists none. This proves native dependency storage lifetime, not loaded ABI
registration, semantic readback or a new host outcome contract.

## 2026-10-12: common runtime persistence-lifetime foundation

The common host now retains successful native action plans and opaque
preparations through the datastore write, accepting them through generic
PluginRuntime::CommitPrepared at the existing backend post-persistence decision
notification. Abort compensates retained native work before release. This is
common host lifetime plumbing, not per-plugin NTP knowledge, a new public
plugin outcome callback or durable native recovery. Worker acceptance still
uses the existing release-only Abort request; it cannot authorize the NTP
context's explicit Complete. Production registration remains disabled.

All 487 local host tests and 53 local external-plugin groups pass.
Startup initialization now also retains native work until required first-boot
persistence succeeds, rather than finalizing inside Initialize.
Generic fixtures check preparations remain retained during persistence, failed
writes abort before restoring old state, and workers retain preparations after
reconciliation until explicit runtime commit/abort. Native Linux/FreeBSD host
runtime validation of this new seam has not yet been rerun; the earlier NTP
native dependency tests are a separate recorded checkpoint.

## 2026-10-12: explicit common ABI v10 outcomes

The common host now exports ABI v10 with required prepared_outcome bookkeeping
before release. Explicit accepted, aborted and recovery-required decisions are
sent over the copied worker protocol rather than reusing release-only Abort for
acceptance. Failed acknowledgement retains the same opaque handle and immutable
outcome, blocks new work and supports live retry. Accepted pending decisions
cannot become aborts. Failed worker abort acknowledgement is reported; failed
native compensation conservatively notifies affected providers of recovery.

All 493 local core tests and 53 external-plugin groups pass. Fresh native
dangd_tests builds on Linux VM 6101 and FreeBSD VM 6201 each pass nineteen
focused generic outcome/lifetime/persistence tests, including actual worker
dispatch and injected native fixture rollback/acknowledgement failures. Builds
retain existing compiler initializer warnings. This is not a live time-daemon
or complete native host regression rerun; earlier NTP VNET evidence is separate.
Normal services and management interfaces were not changed by these fixtures.

NTP still exports ABI v7 and has not wired its persistent context to the new
outcome callback. Provider adoption, administrative retry, durable obligations,
uncertain worker loss/restart, safe unload/shutdown and actual native semantic
readback remain open. No production NTP registration or RFC conformance claim
is added; no provider-specific dangd branch is introduced.

## 2026-10-12: NTP ABI v10 bookkeeping adoption

All 54 local external-plugin groups pass. The development NTP module now exports
v10 and acknowledges outcomes only after validating local checkpoint state.
Validated no-ops and fully applied plans may be accepted; compensation attempts,
partial apply, invalid plan identity and changed outcomes fail closed. Native
unresolved abort/recovery before-images are refused, retaining the host handle
until explicit compensation, not transferring authority to an unregistered
owner. The callback itself performs no native mutation.

Fresh Linux VM 6101 and FreeBSD VM 6201 builds pass loaded v10 module discovery/
contract tests and all six managed-file outcome unit tests. The units use the
FreeBSD action adapter with an injected lifecycle on both platforms, not a live
time daemon. Acceptance/idempotence preserves file bytes/activity; explicit
recovery clears retained checkpoints; bookkeeping adds no service calls.
The valid FreeBSD module example uses port 123, with a separate attributed
port-1123 rejection check. No base ntpd port support is claimed. The Linux
systemd-native harness was updated/compiled but not run live here.

Linux native configuration required missing development headers. A preview
confirmed zero upgrades/removals; libsystemd-dev and libcap-dev were installed
only on the disposable lab guest. Builds used scratch source trees. No normal
daemon, host clock, management interface or Proxmox settings were changed.
Persistent deployment registration, durable obligations/admin recovery retry,
safe unload and actual semantic/NMDA readback remain unfinished. This adds no
production activation or RFC compliance claim.

## 2026-10-12: explicit deployment recovery handoff

All 54 local plugin groups pass. Fourteen action/controller tests pass on each
Linux and FreeBSD guest (nine controller cases). New tests prove no service/file
mutation during explicit handoff, failed-capture retention, failed-undo retry,
unused/completed/compensated refusal, and stale-handle isolation after recovery.
These use managed files and an injected lifecycle on both platforms.

The real FreeBSD ntpd harness also passes explicit handoff/idempotence, lease
release, blocked new work/observation/shutdown and recovery to accepted file bytes
and responsiveness using context-retained dependencies. Its owned daemon/helper
are stopped/reaped and VNET jail removed; the final jail listing is empty.
Only private loopback is used and clock grants remain denied. Startup response
3/0/false does not mean synchronization. No normal service/interface is changed.
This is direct controller evidence, not loaded-ABI registration or operational
state evidence. Production activation, durable recovery and unload remain open.

## 2026-10-13: persistent adapter outcome bridge

All 54 local plugin groups pass after a full rebuild. Nine outcome tests and
fourteen action/controller tests pass on each Linux and FreeBSD guest; loaded
development-module contract tests pass on both. The outcome tests exercise real
managed files with an injected lifecycle and the explicit context adapter:
acceptance/release preserves the daemon; failed compensation/recovery-required
retains the record after host checkpoints die; malformed identity refuses any
handoff; unused abort, reverse undo and foreign checkpoint bindings are checked.

The real FreeBSD base ntpd test additionally passes accepted and recovery-required
outcomes via the same outcome guard/adapter hook used by the module. Explicit
recovery restores accepted file bytes after adapter/mirror release. The owned
daemon/helper are stopped/reaped, VNET removed and final jail listing empty.
Only private loopback is used; clock grants remain denied. Startup 3/0/false is
responsiveness, not synchronization. This is explicit dependency-injected bridge
evidence, not a loaded module with a registered production owner or NMDA state.
Ordinary selection still has no context; production activation, durable recovery,
administrator recovery dispatch and safe unload remain unfinished.

## 2026-10-13: loaded module owner registration

All 56 local plugin groups pass. On both Linux 6101 and FreeBSD 6201, the
separate loaded-owner fixture passes accepted release, exclusive preparation,
failed native undo, immutable/idempotent recovery acknowledgement, retained
recovery after opaque handle release, blocked preparation/shutdown and explicit
retry restoring accepted file bytes. Outcome/release add no lifecycle calls or
file changes. A separate missing-owner bootstrap check refuses initialization.
Ordinary loaded-module contracts pass and confirm no fixture control exports.

The fixture compiles the actual module sources/callbacks with an injected
managed-file/base-ntpd controller and fake lifecycle. It does not change normal
services, guest clocks or interfaces, and is not installed/packaged. This is not
new live daemon evidence (the earlier VNET test is a distinct checkpoint), nor
Linux systemd/chrony behavior. Trusted production bootstrap, loaded live-daemon
validation, unresolved-work unload safety, durable/admin recovery and semantic
operational data remain unfinished. No provider-specific host hook is added.

## 2026-10-13: real FreeBSD loaded owner lifetime

All 56 local groups pass. Injected-lifecycle loaded-owner and ordinary contract
checks pass on Linux and FreeBSD; the ordinary module has no native fixture
registration export. The live FreeBSD harness now loads the same fixture with
a retained service bridge over prevalidated pinned ntpd, foreground process
record, clock-denied jail and bounded readiness probe. The setup strong owner
is dropped after registration; native resources survive in the module owner.

Actual loaded v10 callbacks pass acceptance/release and a failed reverse undo
using an injected stop refusal. Recovery-required acknowledgement is immutable
and idempotent; outcome/release perform no native lifecycle calls or file edits.
Pending recovery blocks new prepare/shutdown and survives opaque-handle release.
Explicit retry restores accepted bytes. Incomplete, duplicate and post-bootstrap
registrations are refused. Observed shutdown reaps the daemon; the private VNET
is removed and the final jail listing is empty. The direct-controller harness
mode also passes again. Only private lo0 is used and clock grants remain denied;
3/0/false startup response is not synchronization. No management/normal service
or Proxmox changes. This closes the live loaded FreeBSD test-boundary proof,
not ordinary production bootstrap, live Linux chrony owner integration, durable/
admin recovery, unresolved-work unload or semantic operational readback.

## 2026-10-13: reusable native owner construction

All 56 local groups pass. Native Linux/FreeBSD builds pass the new read-only jail
policy input test, injected-owner and ordinary-module contracts. The FreeBSD
harmless-fixture jail test passes valid preflight and refuses each clock grant
without launching that fixture, then removes its owned jail; it sets no clocks.

The real FreeBSD VNET harness passes reusable native-owner construction over
root-owned pinned base ntpd, stable child storage and an anchored confinement/
probe bundle. Missing probe/lifetime, zero jail, invalid readiness timeout and
root-directory policy are refused. Construction changes no file bytes, remains
inactive and does not consume its probe. After stopping the previous daemon and
dropping the previous context, explicit actions pass acceptance/release, retained
recovery/retry and observed shutdown/reap. The original loaded-real-owner mode
also passes again. Test jails are removed and final listing empty. Only private
lo0 is configured, clock grants stay denied for ntpd, and normal services,
management interfaces, host clocks and Proxmox are unchanged.

This proves native owner assembly and prior loaded-owner execution as separate
boundaries, not ordinary module bootstrap policy or live Linux chrony owner
integration. Endpoint/probe provenance still needs trusted caller integration;
durable/admin recovery, safe unload and semantic operational publication remain
open. The shared jail helper is provider-neutral; no dangd-specific NTP hook.

## 2026-10-13: module-created native owner policy

All 57 local groups pass. Linux/FreeBSD loaded injected-owner, missing-owner and
invalid-native-policy refusal checks pass. Invalid native policy never falls
back to the fake lifecycle despite a valid fixture path; retained cookie count
balances and no probe executes. Ordinary module contracts confirm no owned-
policy registration export. No new host contract or production switch is added.

The real FreeBSD loaded fixture now constructs its own pinned executable, stable
child storage and native lifecycle via CreateOwnedNtpdContext from retained
confinement/probe policy. The earlier harness daemon is observed stopped first.
Initialization changes no file and starts/probes no daemon. After setup-owner
release, standard callbacks pass acceptance, readiness-failure compensation,
immutable recovery-required release, blocked new work/shutdown, explicit retry
to accepted bytes/active state and observed module-child shutdown/reap. Outcomes
and release add no probe calls or file changes (this mode's counter measures
probes, not all lifecycle calls). Incomplete, duplicate/mixed and late policy
registration are refused. Borrowed-native mode also passes again; final jail
listing is empty. Only private loopback is used and clock grants remain denied.
This closes module-created native bundle execution in the explicit test boundary,
not ordinary production policy, Linux native owner integration, durable/admin
recovery, unresolved-work unload or semantic readback.

## 2026-10-13: explicit production host-clock policy

All 58 local groups pass. Three pure clock-policy cases pass on Linux and
FreeBSD: default denied-jail behavior, explicit host admission, rejection of
jail/test-prefix/temporary exceptions in host mode, missing authority/probe,
timeout and unknown-enum refusal. Pure validation invokes no callbacks.
Native injected-owner and ordinary-module contracts pass on both platforms.

The FreeBSD VNET harness checks host-mode construction only with a deliberately
refusing admission callback: unjailed-root checks pass, admission executes once,
no owner is returned and file bytes stay unchanged. Host discipline is never
granted or activated. Direct and module-created native-owner live tests still
pass solely inside the denied-clock loopback VNET, with observed child/jail
cleanup and final empty jail listing. No normal service, management interface,
host clock or Proxmox changes. The approved production target is host service/
clock discipline, not denied-clock test substitution. Actual OS-agent ownership
admission, ordinary bootstrap, Linux native owner integration and operational
readback remain unfinished. Clock rollback is config/service compensation only,
not reversal of elapsed time or prior discipline corrections.

## 2026-10-13: native clock-agent snapshot veto

All 59 local groups pass. Four focused common-helper cases pass on Linux and
FreeBSD: host candidate attribution without jail inspection, denied-jail proof
requirements, malformed identities/unknown-name limitation and unavailable host
visibility with cleared output. Native injected-owner/ordinary contracts pass.
An initial native test-link omission of process_descriptor.cc was corrected;
final native builds/tests pass, not just the unsupported-platform local build.

The FreeBSD live harness reads real native host process records, identifies its
exact owned ntpd PID/jail, and permits exclusion only through actual clock-denial
verification. Missing verification refuses. Direct and module-created loaded
VNET regressions pass; owned children/jails are cleaned up and final listing
empty. No normal host agent is stopped or asserted absent. All ntpd actions
remain clock-denied and private-loopback; no clock/interface/Proxmox changes.

Host constructor applies the bounded known-agent veto only after administrator
admission. This is a snapshot, not proof of service disablement, future-restart
fencing, UDP endpoint ownership or absence of custom/renamed setters. Conservative
VM-agent false positives are possible. Linux native discovery, persistent OS
exclusion and production listener/control ACL policy remain open. Ordinary
activation and successful host discipline remain untested/disabled.

## 2026-10-13: retained cooperative resource lease

All 60 local groups pass. Four native lease tests and fifteen action/controller
cases pass on Linux and FreeBSD, including a native managed-file/fake-lifecycle
case retaining the advisory lease after abandoned preparation and pending
recovery. Resolution/shutdown does not release authority until final deployment
ownership ends. Separate tests reject missing/unsafe files and names, detect
inode replacement and permission loss, preserve lock ownership and allow final
reacquisition. Local macOS fixtures now canonicalize /tmp to /private/tmp;
trusted-path symlink rejection was preserved rather than bypassed.

Native loaded-owner/ordinary contracts and isolated module-created FreeBSD
ntpd regression pass, with observed child/jail cleanup and empty final listing.
The host-mode constructor requires a pre-provisioned root-private advisory lease
and guards activation with identity verification, but successful host authority
is not admitted/live-tested. No global lease file is created and no normal
service, host clock, management interface or Proxmox changes occur.

The lease fences cooperating actors only, not unrelated services, privileged
replacement or future restarts. Crash releases locks while an owned daemon may
survive; no durable recovery/unload claim. OS-service restart exclusion, endpoint
reservation, safe listener/control defaults and ordinary activation remain open.

## Exact-child UDP binding checkpoint (2026-10-13)

All 61 local groups pass. Three shared UDP tests cover same-family exact/wildcard
matching, wrong ports/non-loopback expectations and cleared output on invalid
authority. Seven targeted outcome/policy/loaded-contract/UDP groups pass on both
Linux and FreeBSD. Linux builds the owner composition but native UDP inspection
fails closed; this is not live Linux NTP ownership evidence.

FreeBSD root direct and module-created denied-clock VNET tests pass. Native
metadata identifies the exact live ntpd child bound at port 123; port 124 and
a forged PID are refused. A still-live client that received the real response
has no server binding and cannot masquerade as its owner. Ordered apply/undo,
failed readiness recovery, retained resources and explicit shutdown still pass.
Final jail listing is empty. LI/stratum/synchronized remains 3/0/0, not sync proof.

Initial FreeBSD compilation exposed a missing netinet/in.h include, fixed before
successful native runs. An overbroad Linux CTest selection also selected unbuilt
historical targets and a process-launch case that failed in this environment;
that run is not counted as passing. The seven explicitly selected built groups
were rerun successfully. No new claim is made for that broader Linux suite.

No normal services, host clocks, management interfaces, global authority files
or Proxmox settings changed. Snapshot binding does not establish exclusive reply
ownership, listener ACL policy, future restart fencing, state readback or crash
recovery. Ordinary activation stays disabled.

## Retained activation-authority checkpoint (2026-10-13)

All 62 local groups pass. Eight targeted groups pass per Linux/FreeBSD, including
six AuthorityTimeService cases: pre-start revocation prevents lifecycle mutation;
every activation repeats both checks; loss during actual ReadyTimeService probing
refuses acknowledgement without automatic undo; explicit stop stays available;
restore-to-active remains refused until authority returns; underlying failure
is not retried; missing check blocks start but not cleanup; captured storage
survives caller release and destruction does not invoke admission.

The FreeBSD host-clock constructor retains admission and checks current policy
and held lease identity before activation and after full readiness. This branch
is compiled and its reusable composition is tested with injected authority and
lifecycle. Successful real host-clock admission is deliberately NOT tested.
Direct and module-created native ntpd VNET regressions still pass with both clock
grants denied, observed cleanup and empty final jail listing. Linux native host
bootstrap remains unavailable. No normal services, host clocks, management
interfaces, global authority files or Proxmox settings changed.

Rechecking admission closes stale construction-time policy reuse; it is not an
OS restart fence or continuous endpoint reservation. The provider still must
implement that admission policy. Failed post-readiness authority can leave a
child live; explicit compensation may stop it, while any required restart stays
pending until authorized. Ordinary activation/readback/crash-recovery gates stay
open; no clock history can be rolled back.

## Revoked-authority recovery checkpoint (2026-10-13)

All 62 local groups pass; seventeen action/controller cases (five action and
twelve controller) pass natively on Linux and FreeBSD. Two new controller cases
use real scratch managed-file transactions: revocation after installation and
actual held-lease permission loss inside ReadyTimeService's injected probe.

Both verify immediate transaction-owned compensation restores bytes and stops
activity but leaves recovery pending when restoration of accepted activity is
unauthorized. Completion is refused; prepared outcome handoff/release keeps
before-images and authority anchored; new work/normal observation/shutdown stay
blocked. Repeated recovery does not bypass admission or run readiness probes.
The permission-loss case verifies retry/release does not repair the lease, and
that the advisory lock stays held after explicit permission repair. Renewed
authority permits explicit recovery and final observed shutdown; resolved retry
is nonmutating. Captured admission storage and locks are released only when the
deployment owner ends.

Initial expectations were corrected to reflect existing transaction-owned
immediate compensation and its combined apply/compensation diagnostic; no
runtime fix was needed. These are real file/lease and injected lifecycle tests,
not a fresh live-daemon run, successful host discipline, continuous OS fencing
or a production activation claim. No normal services, host clocks, management
interfaces or Proxmox settings changed. Existing activation/readback gates stay
open.

## Repeated native clock-agent veto checkpoint (2026-10-13)

All 62 local groups pass. Five shared clock-agent cases and six targeted groups
pass per Linux/FreeBSD. New invalid-authority cases refuse partial and forged
child records and clear stale output. FreeBSD host activation/readiness now also
repeats the native known-agent scan, alongside retained admission/lease checks;
successful real host-clock admission remains deliberately untested.

Direct and module-created denied-clock FreeBSD VNET regressions pass. Real host
snapshots exclude only the exact procdesc-owned ntpd and retain the parent;
forged exemption and exited helper procdescs refuse/clear output. Exempting a
live client leaves its separately owned server in the veto, even in the same
jail. Native lifecycle/readiness, failed undo/recovery, explicit stop/reap and
jail cleanup still pass, final listing empty. Initial live harness expectations
were corrected to stop assuming it owns the module-created child after transfer;
the production inspector was unchanged by that test correction.

FreeBSD rc.d/ntpd was inspected read-only: its independent start path is not
fenced by these snapshots. No rc configuration, normal service, host clock,
management interface, global authority file or Proxmox setting was changed.
Native Linux process discovery remains unavailable. A clean boundary snapshot
is not continuous exclusion, endpoint reservation or proof of no custom setter;
OS restart fencing, ordinary activation/readback and crash recovery stay open.

## Linux persistent-mask admission checkpoint (2026-10-13)

All 63 local groups pass. Three portable policy cases pass on Linux/FreeBSD:
only persistent masks with masked loaded state and stable inactive/failed state
qualify; runtime/disabled/unknown/transitional/stale loaded states refuse; only
conservative exact service names are accepted. Linux native module builds pass.

The explicit root-only Linux D-Bus test passes: a missing service and runtime
mask refuse admission; a persistent inactive mask passes; StartUnit reports
UnitMasked; explicit unmask revokes admission and the unique test mask is removed.
No executable definition is installed or started. Only test-owned masks are
modified; manager definitions are reloaded through the native API.

Initial live runs identified FileNotFound as the manager's missing-unit-file
error and showed RefUnit refuses masked units. The test handles the former;
the production helper reads masked-unit properties without weakening existing
lifecycle RefUnit safeguards and requires loaded state masked. Cleanup of test
masks is verified. No normal clock-service masks, clocks, management interfaces
or Proxmox settings changed. This is not a successful host NTP activation or
proof across reboot; runtime-state refusal is portable policy evidence.

The shared reader is not yet called by a production NTP bootstrap. Complete
competing-unit/alias policy, Linux process/endpoint authority, FreeBSD service
fencing, administrative migration and activation/readback/crash-recovery gates
remain open. Named-unit masking does not fence privileged/direct/alternate-unit
starts or prove absence of lingering processes.

## Explicit Linux NTP admission checkpoint (2026-10-14)

All 64 local groups pass. Seven explicit admission-policy cases pass on Linux
and FreeBSD: construction has no callbacks; incomplete/unsafe/duplicate/self-
conflicting/oversized policies refuse; frozen lists and authority dependencies
survive caller release; mask refusal short-circuits with exact unit attribution;
revocation during a clean scan refuses; late inspection/admission expires the
aggregate budget without more unit calls; unsupported native factory refuses.

Native Linux disposable-mask tests now exercise the production admission factory
over injected in-memory service activity. Missing masks prevent activity; a
persistent loaded/inactive mask admits it; actual StartUnit still returns
UnitMasked. Explicit test unmask during delegated activity makes the post-check
refuse, with no implicit stop or retry. Further activation is blocked while
observation/explicit stop works even after additional admission is revoked.
Only test-owned masks are changed, manager definitions reloaded through D-Bus;
final mask removal is verified. No clock daemon or normal service is started.

The native inhibition helper now shares an aggregate method-call budget and
refuses over-budget acknowledgement; the default remains five seconds, not five
seconds per method. Bus connection/kernel delays and arbitrary trusted callbacks
are not preemptible real-time guarantees. Tests cover deadline logic with injected
delays, not an intentionally stalled real bus.

This closes explicit mask-policy/activation-guard composition, NOT production
NTP registration, real chrony ownership/readiness, complete unit/alias policy,
global Linux process exclusion or equivalent FreeBSD fencing. The supplied
lifecycle must separately prove the declared owned-unit identity. Real clock
services, host clocks, management interfaces and Proxmox remain untouched;
normal activation/readback and durable recovery gates stay open.

## Canonical Linux service lifecycle checkpoint (2026-10-19)

All 65 local groups pass. Seven unit-binding cases pass per Linux/FreeBSD: frozen
name/operation lifetime and nonmutating construction/destruction; invalid names
and incomplete operations; alias refusal before observation/start/stop; remap
during observation clears stale activity; remap after mutation refuses without
implicit undo/retry and explicit cleanup waits for restored identity; underlying
failure diagnostics survive; invalid/native-unsupported factory refuses.

Linux native tests now construct the actual lifecycle from policy. A unique
temporary oneshot running /usr/bin/true with CAP_SYS_TIME excluded is started,
observed active, and stopped through the bound factory. Its native alias resolves
to the canonical Id but cannot observe or stop the active unit through an
alias-declared policy. Revoked additional admission does not block explicit stop
while canonical identity remains valid. Invalid/missing identity outputs refuse.
All test unit/alias files and masks are cleaned; no normal clock unit, host clock,
management interface or Proxmox setting changes.

This closes name-to-lifecycle construction/boundary canonical checking, not a
pinned process/executable identity, trusted definition/argv/credential policy,
atomic remapping exclusion, real chronyd owner/readiness, production registration
or FreeBSD service fencing. Native tests are harmless actual systemd lifecycle
evidence, not NTP protocol synchronization/readback proof. Existing admission
budget and native lifecycle method/job bounds remain separate.

## Verified chrony execution checkpoint (2026-10-19)

All 66 local groups pass. Seven execution-verifier cases pass per Linux/FreeBSD:
pure construction/refusal; explicit clock-mode capability/argv matching without
secret disclosure; hooks/credentials/definition/command override refusal; no
lifecycle mutation on bad preflight and cleanup after revocation; active-process
attestation and changed MainPID refusal; stale activity/zero/unverified process
refusal; native factory unit mismatch/unsupported-platform refusal.

Linux native tests pass with real root-owned scratch wrapper/fragment files and
actual systemd unit metadata. The new native factory rejects the non-clock
oneshot's incompatible execution policy before starting it; a pidfd/proc check
rejects an unrelated executable identity. Existing canonical lifecycle/alias,
mask revocation and cleanup checks still pass. All test-owned unit/alias/mask
artifacts are removed, with scratch cleanup handled by the fixture. Initial test
lambda indentation warnings were corrected before final native rebuilds.

No positive real-chronyd run is claimed: /usr/sbin/chronyd is not executable on
this Linux lab host. Host-discipline metadata policy is tested purely, not by
granting clock privileges or changing a host clock. No normal clock service,
management interface or Proxmox setting changes. Executable/argv/four-UID/MainPID
checks are snapshots, not retained process or namespace/cgroup/GID authority.
Real chronyd configuration acceptance, readiness/readback, production bootstrap,
FreeBSD service fencing and durable recovery remain open.

## Private real-chronyd execution checkpoint (2026-10-29)

Eight verified-execution cases pass on Linux and FreeBSD, including explicit
notify/exec matching, unknown mode refusal and exec lifecycle/process checks.
All 66 local CTest groups pass. Native Linux default and optional real-daemon
fixture runs pass after rebuilding the changed sources.

Debian 13's chrony 4.6.1-3+deb13u2 package was downloaded and extracted without
installation or maintainer scripts. A root-owned private binary under a unique
/usr/local/libexec directory was used with native D-Bus lifecycle calls. Initial
/run staging could not execute because that mount is noexec; no mount policy was
changed. Type=notify then timed out because this build did not notify; explicit
Type=exec is now supported, with no automatic policy downgrade. Both failed
attempts were cleaned before retrying.

The successful run starts foreground chronyd with -x, -u root and the private
wrapper, with NoNewPrivileges and CAP_SYS_TIME excluded by systemd. The journal
reports clock control disabled. Native executable inode/argv/four-UID/MainPID
checks and active observation pass. Invalid wrapper content refuses observation
and clears stale activity; exact explicit stop still succeeds and independent
canonical observation confirms inactivity. Port 0 disables NTP listening,
cmdport 0 disables UDP control, and the Unix control socket is scratch-local;
there are no upstream sources. Unit/alias/masks/configuration are removed after
each run. Uncertain stop/cleanup instead retains scratch for explicit recovery.
Both staged root-owned binary directories were also removed after validation;
the extracted package remains in the existing user-owned build scratch for retest.

No normal chrony package/service, management interface, host clock or Proxmox
configuration changed. The additional host-authority callback is a fixture stub,
not evidence of global exclusion. No protocol exchange, endpoint ownership,
synchronization, semantic configuration readback or host discipline is proved.
Retained process/cgroup/namespace/live-group authority, production bootstrap,
FreeBSD service fencing and durable recovery remain open.

## Private-network real-chronyd readiness checkpoint (2026-10-29)

All 66 local CTest groups pass. Native Linux default, --chronyd execution-only
and --chronyd-readiness modes pass with the changed fixture. The readiness mode
uses the same privately extracted Debian chronyd 4.6.1 binary, Type=exec, -x,
NoNewPrivileges and no CAP_SYS_TIME. PrivateNetwork=yes confines the service to
its disposable loopback namespace; no management or private-LAN interface is
used. Port 123 and the stratum-8 local reference are test-only; no upstream
source or UDP command endpoint is configured.

The test opens the service MainPID's network namespace, requires it to differ
from the current test thread's namespace, and enters it only in a joined worker
thread. The worker refuses interfaces other than lo; final namespace snapshots
require the service namespace unchanged and the main thread still in its original
namespace. Execution-only mode proves shared-host-namespace refusal before UDP
I/O, with cleared output. Probe retries share one deadline while waiting for
startup; MainPID is rechecked and verified activity brackets the operation. Probing port
124 fails readiness while activity remains true; explicit stop and a later
restart succeed. The real port returns a correlated NTPv4 response with stratum
8 through the existing production UDP parser. Invalid wrapper observation and
exact cleanup checks continue to pass. No normal clock service/package, host
clock, lab interface or Proxmox configuration is changed. Test units/aliases/
masks/scratch and the staged root-owned binary are removed after validation.

Only Linux-specific test/build code changes here; no production adapter or
FreeBSD implementation changed, and no new FreeBSD live validation is claimed.
Initial regeneration exposed the older sparse remote source tree; the complete
tracked source set was copied into the existing disposable scratch before the
successful build. Production readiness still needs retained identity/exclusive
endpoint authority and an outer admission check after the full readiness step.
The namespace helper is test-only and snapshot-based, not a production owner or
responder-attribution mechanism. Local-reference wire synchronization is not
external synchronization, clock discipline or full semantic configuration
readback. Ordinary registration, FreeBSD fencing and durable recovery stay open.

## Owning readiness and post-probe admission checkpoint (2026-10-29)

All 66 local CTest groups pass. Ten execution-verifier cases and twelve readiness
cases pass per Linux/FreeBSD. Added cases cover pure construction/native refusal,
frozen endpoint policy, retained probe dependencies, storage-only destruction,
exact outer-admission/start/observe/probe/observe/admission order, revoked final
admission, blocked further activation, probe diagnostics without a final
admission or implicit stop, and explicit cleanup. Inactive observation still
requires independent lifecycle authority; unknown activity never becomes false
success. Active observation/start still require trusted execution inputs.

Native Linux default, execution-only and private-network readiness modes pass.
The readiness mode now uses CreateNativeReadyChronyTimeService, with one outer
retained systemd admission guard over the full readiness step. After a valid
real chronyd reply, the test removes only its disposable competitor mask through
native D-Bus calls. Final admission rejects success while activity remains true;
another start refuses without probing. Explicit stop succeeds, the fixture mask
is restored, and re-admitted restart succeeds. A subsequently tampered wrapper
refuses active observation, but the owning readiness composite can stop and
confirm canonical inactivity without revalidating that revoked input. All
fixture-owned units/aliases/masks/configuration/staged binaries are cleaned.

FreeBSD source copying initially produced future mtimes and a repeated CMake
regeneration failure; recopying into the disposable build scratch with guest-
local extraction times resolves this without changing its clock. No normal
service, host clock, LAN/management interface or Proxmox setting changes. The
native factory remains unsupported on FreeBSD; its portable tests are not a live
FreeBSD chronyd claim. The additional host-authority callback and namespace probe
remain fixture implementations, not global exclusion or production ownership.

This closes explicit post-readiness admission ordering and owning composition,
not retained/exclusive UDP endpoint/process/namespace authority, full semantic
configuration readback, external synchronization, ordinary owner registration,
FreeBSD service fencing or durable recovery. Probe/admission/lifecycle bounds
remain separate. No core runtime or ABI change.

## Credential hardening: local-only checkpoint (2026-11-13)

Full local build and 67/67 CTest groups pass, including six new shared parser
cases for exact four-slot UID/GID identity, unordered-but-exact supplementary
membership, missing/duplicate records, field counts, signed/overflow/trailing
tokens, bounded snapshots/group sets, empty expected sets and diagnostic hygiene.
The common helper is portable and performs no native I/O. The Linux process
inspector and root execution profile now call it; the opt-in real-daemon fixture
includes primary/supplementary mismatch cases, but those native edits have not
yet been compiled or run on Linux. No fresh FreeBSD rerun is claimed either.

Lab access stopped at Proxmox SSH verification. The user independently confirmed
the offered ED25519 host-key fingerprint; that public key was added only to the
workspace-private lab known-hosts file and strict checking retained. Root login
then failed with Permission denied (publickey,password). The available agent key
is loaded, but server authorization needs restoring. No host-key bypass, global
SSH change, remote file transfer, package installation or daemon activity took
place. Native validation and commit of the integration are pending restored
access; previous live evidence must not be reused as proof for these edits.

## Connectivity recheck (2026-11-19)

Rebuilt locally and reran all 67 CTest groups successfully. Native credential
integration remains unvalidated and uncommitted. Both pve and the documented
pve.dogwood.com hostname fail local DNS resolution; pinned-key SSH to the
recorded 192.168.230.64 address times out on port 22. Retrying outside the sandbox
produces the same failures. No new SSH authentication result is available because
the current attempts do not reach that stage; the earlier root-key rejection
must be rechecked after connectivity returns. The SSH Manager connector has no
configured servers, so it offers no alternate configured route. No remote tests,
transfers, services, clocks, network settings or trust records were changed.
Restore the lab network/VPN route or confirm an updated Proxmox address before
resuming Linux/FreeBSD validation. Strict pinned-key checks remain required.

## Local sanitizer and access recheck (2026-11-24)

Proxmox is reachable again through the pinned host key, but root SSH rejects the
loaded client key with Permission denied (publickey,password). The SSH Manager
connector still has no configured servers. No guest transfer, test or remote
mutation occurred. Native integration remains uncommitted pending Linux/FreeBSD
validation; current root supplementary-group expectations still need live proof.

The local full build succeeded, but the first CTest run passed only 66/67 groups:
dangd startup aborted in dyld because its existing Homebrew libssh.4.dylib was
missing. Restored the libssh 0.12.2_1 dependency without changing source or
disabling SSH support. The subsequent complete CTest run passes 67/67 groups.

A standalone scratch harness also ran 20,000 deterministic credential mutations
under AddressSanitizer and UndefinedBehaviorSanitizer with no findings. It checks
success/error consistency and, for accepted snapshots, rejection after duplicate
Uid insertion or mismatched primary/supplementary policy. Inputs include valid
root records, duplicates, arbitrary byte edits and oversize snapshots. The
harness/build are retained in /tmp/dang-credential-sanitize-JKdtLS for inspection.
This bounded run is not exhaustive or native-process evidence. An initial
libFuzzer link attempt failed because the current Xcode toolchain lacks its
fuzzer archive; the successful fallback uses deterministic mutations, not a
libFuzzer coverage-guided campaign. No clock, normal service or network setting
changed. Lab SSH authorization is still required to complete native validation.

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

## Credential integration: native validation completed (2026-12-03)

After approved lab access repairs, strict pinned-key SSH and passwordless sudo
work on Linux 6101 and FreeBSD 6201. Copied the current tracked and new parser
sources into fresh user-owned scratch trees, without modifying existing guest
checkouts. Guest-local extraction times avoid the old FreeBSD regeneration
loop; no clock adjustment was made. Scratch locations retained for inspection:

- Linux: `/tmp/dang-native-20261203-MArnvp` (Debian kernel
  `6.12.111+deb13-amd64`, GCC 14.2.0, GoogleTest 1.15.0).
- FreeBSD: `/tmp/dang-native-20261203-kMICEs` (16-CURRENT, Clang 21.1.8,
  GoogleTest 1.16.0). This is the existing guest, not the refreshed template.

Configured CMake/Ninja with testing enabled and a copied current plugin API
header. Built the NTP module, test owner fixture and relevant native/portable
executables with the project's strict warning flags. The selected CTest run is:

```sh
ctest --output-on-failure --output-junit ntp-results.xml \
  -R '^(rfc9249_|native_process_|native_persistent_service_fence_policy)'
```

Final results: **32/32 groups per guest**, including **7/7 credential parser
cases**. Reports remain in each scratch `build/ntp-results.xml`. The complete
local macOS rebuild/rerun passes **67/67 groups**. These native subsets do not
include a fresh dangd startup/core suite or all other plugins.

### Live failure found and corrected

The first real Linux chronyd run refused the staged supplementary set `{0}`.
Test-only failure diagnostics showed all four UID/GID slots equal to zero and
an empty `Groups:` record. Primary GID 0 does not imply supplementary membership.
Corrected both native call sites to require the exactly empty set, not to ignore
group checks or accept either profile. Added a portable root-specific regression
proving that empty succeeds only for empty policy and `{0}`/`{1}` are refused.
Failure diagnostics print only kernel UID/GID/Groups records, not argv, environment
or the complete proc snapshot; production parser errors remain content-free.

Downloaded/extracted Debian chrony 4.6.1-3+deb13u2 without installing its package
or service scripts. Staged only its executable in a unique root-owned directory
under `/usr/local/libexec`. The explicit `systemd_fence_native_test` passes in
all three modes: default harmless fixture, `--chronyd`, and
`--chronyd-readiness`. Live checks verify the exact UID/GID/empty-group profile
and refuse wrong UID, wrong GID and nonempty expected group policies. These are
policy-mismatch checks against the real process, not deliberate live privilege
mutation. Existing persistent-mask, canonical-unit, wrapper-tampering, wrong-port,
post-probe admission revocation, explicit stop and restart checks also pass.
Readiness serves only stratum-8 loopback replies inside a distinct private
network namespace, with `-x`, no CAP_SYS_TIME and no upstream sources.

All fixture-owned units, aliases, masks and daemon files were removed; no
chronyd remains. Removed the staged executable/directory after confirming cleanup.
Normal systemd-timesyncd remains active/running/enabled and chrony remains inactive.
No normal time-service configuration, host clock, LAN/management interface or
Proxmox configuration was changed by this validation.

### FreeBSD native safety reruns

The explicit clock-jail launch harness passes jailed-state attestation and
refusal of either clock grant before fork, then stops/reaps its harmless child
and removes its owned jail. The real base ntpd private-VNET harness also passes
UDP ownership/forged-PID refusal, stop/install/start, rollback, post-start
readiness compensation, failed-recovery retry, configuration removal/restore,
ordered adapter actions, persistent context recovery and dependency lifetime.
Owned daemon/helper processes are stopped/reaped and the VNET jail is removed;
final `jls -n` is empty. Normal ntpd was not running before the test and was not
started as a host service. No management NIC is attached to the test VNET.

This closes the pending credential-integration validation checkpoint. It does
not establish retained/exclusive process, namespace, cgroup or UDP endpoint
authority, semantic configuration readback, external synchronization, ordinary
production owner registration or durable recovery. Snapshot checks cannot prevent
credential changes or re-exec after inspection. The FreeBSD parser run verifies
portable Linux-status grammar, not Linux proc behavior on FreeBSD. No per-plugin
awareness or non-contract runtime dependency was added to dangd.

## User/PID namespace snapshots (2026-12-03)

Extended the explicit Linux root profile with a shared native helper requiring
user and active-PID namespace equality with the trusted inspector thread.
Genuine procfs directory checks and namespace-kind ioctls refuse ordinary files,
incorrect directory types, unavailable metadata and mismatches. Namespace handle
device/inode comparison follows the [Linux namespace documentation](https://www.man7.org/linux/man-pages/man7/namespaces.7.html).
The code deliberately reads `ns/pid`, not the future-child namespace handle.
It neither changes namespace nor launches commands; inspector host-context
provenance remains a separate provider obligation.

Reused the two isolated scratch trees above, copying changed/new source files
with guest-local extraction times. Rebuilt all Linux consumers of the inspector,
the NTP module/test-owner module, and the new namespace suite; built the portable
namespace refusal path on FreeBSD. Final selected CTest runs pass **33/33 on each
guest**, with XML reports at `build/ntp-namespace-results.xml`. Full local rebuild
and all **68/68 CTest groups** pass. These remain focused native subsets, not
full dangd/core/all-plugin native results.

Linux's explicit root `process_namespaces_test` passes **6/6 without skips**:
invalid/ordinary descriptor refusal, self equality and cleared errors, proc-root/
ordinary-directory refusal, a matching live child, a genuinely different user
namespace, and a grandchild with a different active PID namespace. Only child
processes call unshare; pipe EOF releases them and their parent reaps them on
test completion/assertion/skip. Ordinary unprivileged CTest may skip creation of
private namespaces when kernel policy denies it; the explicit root run supplies
the positive isolated-child evidence. FreeBSD and macOS run two fail-closed
tests, not Linux namespace emulation.

Restaged only the previously extracted Debian chronyd executable into a unique
root-owned `/usr/local/libexec` directory. All three explicit Linux fence modes
pass again: default harmless lifecycle, clock-denied real chronyd, and isolated
private-network readiness/revocation/cleanup. Wrong UID/GID/nonempty group
policies still refuse. This confirms namespace checks do not accidentally
require the daemon to share the inspector's network namespace. Confirmed no
remaining chronyd or test unit/alias/mask, then removed only the staged executable
and directory. Normal timesyncd remains active/running/enabled; chrony remains
inactive. No normal service, clock, management/LAN interface or Proxmox change.

This completes relative user/PID namespace snapshot checking only. Initial-host
provenance, retained process identity, mount/network/cgroup authority, endpoint
exclusivity, semantic readback, production registration and durable recovery are
still open. No per-plugin dangd behavior or public ABI change was introduced.

## Exact systemd service-cgroup snapshots (2026-12-03)

Extended the common native systemd policy snapshot with the Service interface's
[ControlGroup property](https://www.freedesktop.org/software/systemd/man/256/org.freedesktop.systemd1.html).
The explicit verifier passes that value with MainPID into its trusted process
callback, then requires both values to remain unchanged in the final snapshot.
The native inspector reads cgroup metadata from the same retained proc directory
used for executable/argv/credentials/namespaces and rejects exit afterwards.
The bounded pure parser supports only the kernel's
[unified cgroup-v2 record](https://docs.kernel.org/admin-guide/cgroup-v2.html),
not legacy/hybrid hierarchies or inferred unit-name paths.

Added six parser cases covering exact membership, one optional LF, mismatched
ancestor/descendant/other paths, legacy/hybrid/duplicate/malformed records,
root/traversal/ambiguous policies, supported literal punctuation, length/NUL
bounds and content-free errors. Two new portable verifier cases check a valid
cgroup change during attestation and missing/root/noncanonical live metadata.
Refused activity clears output; changed post-start state remains for explicit
stop, which continues to work after membership metadata is revoked.

Both scratch builds recorded above pass **34/34 selected CTest groups**, with
`build/ntp-cgroup-results.xml` retained. The cgroup parser passes **6/6** on each
guest and the verifier now passes **12/12**. Full local rebuild/CTest passes
**69/69 groups**. These remain native subsets, not a full core/all-plugin suite;
FreeBSD validates portable grammar/composition, not Linux kernel membership.

Linux's three explicit native fence modes all pass. The real clock-denied daemon
matches its manager-reported exact cgroup and refuses empty, root, descendant and
unrelated cgroup policies. Subsequent verified activity remains true, demonstrating
that mismatch checks do not implicitly stop or migrate it. These vary expected
policies; no real process was migrated to exercise a race. Injected composition
tests supply the metadata-change case. Existing namespace/credential guards,
private-loopback readiness, wrong-port refusal, post-probe mask revocation and
explicit stop/restart/cleanup still pass with -x and no CAP_SYS_TIME.

Confirmed no remaining chronyd or test unit/alias/mask, removed the uniquely
staged executable/directory, and observed normal timesyncd active/running/enabled
and chrony inactive. Normal services, clocks, interfaces and Proxmox settings
were not changed. The new production code performs only native reads, not
cgroup writes, process migration, helper commands or automatic repair.

The supported profile is exact non-root canonical ASCII cgroup-v2 membership;
delegated descendants and legacy/hybrid layouts fail closed. The provider must
establish compatible manager/inspector cgroup namespace views and inspector
initial-host provenance. String snapshots do not retain kernel cgroup identity,
prevent migration/path recreation, fence outsiders or establish endpoint
ownership. These, semantic readback, ordinary owner registration and durable
recovery remain open. Only external plugin/shared code changes; dangd has no
provider-specific behavior or ABI extension.

## Retained process identity across readiness (2026-12-03)

Added the shared owning `ProcessIdentity` contract and explicit Linux
`PinChronyProcess` implementation. The token retains pidfd, proc-directory and
trusted-executable handles, then revalidates the same process against frozen
argv/credential/cgroup policy and current namespace snapshots. The
[pidfd interface](https://man7.org/linux/man-pages/man2/pidfd_open.2.html) supplies
exit observation independently of numeric PID lookups. The old boolean helper
still performs one-shot validation; the explicit verified/readiness factories
now use owning tokens instead of it.

The verifier holds one token across active observations, repeated start calls,
the readiness probe and final observation. It checks a held token before another
start delegation, never replaces one after refusal, and retains it after unknown
metadata/stop/exit state. Release for recapture requires canonical inactivity and
original-process exit; a manager-inactive/live-process contradiction refuses.
Destruction closes resource references only, not daemon lifecycle or recovery.
Initial manager-to-process association remains a separately trusted snapshot.

Six new portable cases cover capture reuse, refusal without reacquisition after
identity loss, unknown stop observation, destructor nonmutation, inactive-manager/
live-process or unknown-exit contradictions, and replacement during readiness
followed by explicit stop/fresh restart. The verifier passes **18/18 on each
native guest**; all **34/34 selected groups per Linux/FreeBSD** and **69/69 local
groups** pass. Reports are retained in each prior scratch tree at
`build/ntp-retained-identity-results.xml`. FreeBSD uses injected owning tokens,
not Linux pidfds; the ordinary native FreeBSD factory remains unsupported here.

All three explicit Linux fence modes pass again. The private-network probe now
optionally stops/starts only its exact disposable clock-denied service after a
valid response. Final acknowledgement refuses the replacement; a further start
is rejected before any new probe/delegation. Explicit stop then fresh start
obtains a new token and succeeds. Fixture observers explicitly acknowledge each
intentional inactive boundary rather than carrying stale tokens across another
observer's stop/start. A separately retained original pidfd refuses after process
exit even with the original PID/cgroup arguments, and exit output is checked
before/after shutdown, including missing-output refusal. No forced kernel PID
reuse, same-process re-exec race or cgroup migration was attempted.

Owned services, aliases, masks and daemon files are removed; no chronyd remains.
Removed the unique staged executable/directory only after cleanup verification.
Normal timesyncd stays active/running/enabled and chrony inactive. No normal clock
service, clock, LAN/management interface or Proxmox configuration changed.

This closes retained process-instance continuity within one verifier's active
period, not full exclusive ownership: atomic initial association, same-process
re-exec/credential/namespace changes, retained kernel cgroup identity, migration/
recreation fencing, endpoint attribution/exclusivity, semantic readback, ordinary
owner registration/unload and durable recovery remain open. No new dangd runtime
feature, plugin-specific core behavior, public ABI extension or helper command.

## Retained cgroup directory and reader view (2026-12-03)

Added a shared owning cgroup identity over genuine cgroup-v2 filesystem root/leaf
and reader cgroup namespace descriptors. Native verification checks filesystem
type, namespace kind and open-object device/inode identity, walking each canonical
component without following symlinks. It reopens the current root/leaf only to
compare with retained references, never replaces the baseline. The NTP process
token owns this guard and verifies it before/after process membership inspection.
The [cgroup namespace documentation](https://www.man7.org/linux/man-pages/man7/cgroup_namespaces.7.html)
explains why the reader's view is part of snapshot provenance; matching that
captured view still does not prove its initial compatibility with the manager.

Final local rebuild/CTest passes **69/69 groups**. Both existing scratch trees
pass **34/34 selected native groups**, with reports retained at
`build/ntp-cgroup-identity-results.xml`. The explicit Linux root cgroup suite
passes **10/10 without skips**: six record-grammar cases, invalid capture policy,
valid retained object/destructor nonmutation, missing/recreated same-path refusal
without baseline replacement, and child-only cgroup namespace drift refusal with
the parent view still valid. The namespace child is reaped. FreeBSD/macOS pass
**8/8** parser/invalid-policy/unsupported-factory cases, not Linux kernel behavior.
Unprivileged Linux CTest deliberately skips the three root-only empty-cgroup
fixtures; the separate root run supplies their actual evidence.

Only unique empty cgroups beneath the lab guest's cgroup-v2 root were created
and removed; no process was migrated and no controller limits/subtree settings
were written. Fixture destruction removes only its exact empty leaf/root, never
recursively deletes or operates on an existing service cgroup. Final root listing
contains no fixture-prefix directories. Root/mount replacement and real process
migration races were not exercised; do not infer that evidence from these cases.

All three explicit Linux NTP fence modes pass again with the new guard, including
real clock-denied chronyd, exact credential/cgroup checks, post-reply process
replacement refusal, explicit fresh capture/recovery and private-loopback NTP
readiness. Confirmed no remaining test daemon/unit/alias/mask; removed the staged
executable/directory. Normal timesyncd remains active/running/enabled and chrony
inactive. No clocks, ordinary service configuration, LAN/management interface or
Proxmox settings were changed.

This closes cgroup directory-object continuity and reader-view drift detection
after capture, not atomic initial manager/process/cgroup association, migration
between observations, privileged outsider exclusion, endpoint authority, semantic
readback, normal owner registration/unload or durable recovery. No provider-
specific dangd behavior or public plugin ABI extension.

## Shared Linux UDP binding inspection foundation (2026-12-03)

Extended `ReadOwnedUdpBindings` from FreeBSD-only metadata inspection to Linux
retained pidfds. A pure bounded fdinfo parser requires one matching positive Pid
record; the native path checks genuine procfs, descriptor type and liveness,
enumerates at most 4096 target descriptors, and queries duplicates obtained from
[pidfd_getfd](https://www.man7.org/linux/man-pages/man2/pidfd_getfd.2.html).
Native socket type/domain/protocol/local-address queries filter IPv4/IPv6 UDP.
No socket payload, shared file offset/status flags, process lifecycle or network
configuration is changed. Temporary duplicate references can briefly extend
socket/file lifetimes, and are closed before return.

Permission denial, unsupported calls, malformed identity, descriptor churn,
forged PID pairs and exit refuse with cleared output, never empty-success or a
shell/socket-table fallback. Trusted procfs/namespace provenance and kernel
inspection permission remain deployment requirements, not automatically repaired
host settings. Added two portable fdinfo cases covering exact identity, bounds,
duplicate/malformed/missing fields and diagnostic hygiene; the descriptor policy
suite now has five cases. Fixed an initial Linux-only constructor shadow warning.

Final full local build/CTest passes **69/69 groups**. The broadened native filter
includes existing UDP matching and the new native contract group:

```sh
ctest --output-on-failure --output-junit ntp-udp-owner-results.xml \
  -R '^(rfc9249_|native_process_|native_persistent_service_fence_policy|native_udp_owner)'
sudo ./udp_owner_native_test
```

Both scratch trees pass **36/36 selected groups**. Explicit root socket suites
pass **5/5 on Linux** and **4/4 on FreeBSD**, without skips: ordinary-fd refusal
and borrowed-handle preservation, exact-child IPv4/IPv6 ephemeral loopback
bindings and continued activity, forged PID refusal without stopping the actual
child, and exited-child refusal clearing stale output. Linux also marks only a
fixture child nondumpable and drops only a separate observer child's capabilities;
that observer must refuse inspection, while the original privileged parent still
succeeds. No account, ptrace sysctl, global capability or service policy changed.
Unprivileged CTest deliberately skips the permission-sensitive socket fixtures.
All fixture children/sockets are released/reaped through exact owned references.
Native reports remain in the prior scratch `build/ntp-udp-owner-results.xml` paths.

The real FreeBSD base-ntpd private-VNET regression also passes binding provenance,
wrong-port/forged-PID refusal, ordered apply/rollback, readiness compensation,
recovery retry, removal/restore and persistent owner/dependency lifetime checks.
The daemon/helper are stopped/reaped and the private VNET jail removed; final
`jls -n` is empty. No normal time service, clock, LAN/management interface or
Proxmox setting was changed. The Linux clock-daemon live fixture was not rerun
for this common-helper change; earlier live evidence remains separately dated.

This is socket provenance at snapshot/duplication time, not a retained endpoint
lease, SO_REUSEPORT exclusion, response attribution or network-namespace identity.
Descriptor churn/permission/exit failure paths are fail-closed, not proofs of
continuous ownership. The new Linux utility is not yet coupled to ordinary NTP
readiness/registration. That integration, exclusivity/attribution, semantic
readback and production/durable ownership remain open. No per-plugin dangd code
or public plugin ABI extension.

## Same-process verified readiness integration (2026-12-04)

The explicit verified-ready composition and native Linux readiness factory now
require matching UDP binding snapshots from the same retained process token
before and after the caller's mandatory trusted protocol probe. Complete manager/
process checks bracket each scan. Successful absent-binding scans alone may wait
for asynchronous startup; denied, unsupported, changing or exited inspection
refuses immediately. Wait/probe/final scan share a steady-clock guard budget;
over-budget replies refuse acknowledgement, but calls cannot be forcibly
preempted and lifecycle/admission/final-activity checks retain separate bounds.

Full local build/CTest passes **69/69 groups**. Existing native scratch trees
pass **36/36 selected groups each**, with reports in
`build/ntp-owned-readiness-results.xml`:

```sh
ctest --output-on-failure --output-junit ntp-owned-readiness-results.xml \
  -R '^(rfc9249_|native_process_|native_persistent_service_fence_policy|native_udp_owner)'
./ntp_verified_chrony_test --gtest_brief=1
```

The verifier executable passes **26/26 cases on both native OSes** (eight new
cases). New coverage includes pure construction, before/after success, absent
binding timeout, immediate inspection failure, unsupported capability refusal,
binding loss after a valid reply, metadata change within inspection, asynchronous
binding appearance without recapture, and a probe exhausting its shared budget.
Unsupported-capability refusal is separate from the inspection-failure case.

On Linux, all three privileged `systemd_fence_native_test` modes pass: no daemon,
`--chronyd`, and `--chronyd-readiness`, using the retained extracted Debian
chronyd staged in a unique root-owned executable directory. The readiness mode
uses only private network namespace loopback; chronyd runs with `-x` and no
CAP_SYS_TIME. It verifies actual stratum-8 replies with same-process binding
checks, wrong-port timeout without invoking the protocol probe, post-reply mask
loss, daemon replacement, explicit stop/re-admission and wrapper-revoked cleanup.
The strengthened wrong-port assertion was rerun successfully. All fixture units,
masks, daemons and staged executable directories were removed. Normal timesyncd
remains active and chrony inactive. No host clock, normal service settings,
LAN/management interface or Proxmox changes.

FreeBSD validates portable injected composition here, not Linux pidfd/native
factory support. Prior explicit root socket and real FreeBSD VNET results remain
separately dated above; they were not rerun for this integration checkpoint.
Snapshot binding ownership is not reservation, SO_REUSEPORT exclusion or reply/
network-namespace attribution. Independent trusted probe authority, atomic
bootstrap association, mutable execution fencing, semantic readback, ordinary
production ownership and durable recovery remain open. No per-plugin dangd code
or public plugin ABI change.

## Retained Linux process network namespace (2026-12-04)

The shared `PinLinuxProcessNetworkNamespace` helper pins a genuine process ns/net
object and verifies native namespace type and device/inode identity without
refreshing its baseline. The Linux chrony process token retains it alongside
pidfd/proc/executable/cgroup identity and checks continuity around both process
verification and UDP inspection. Failures retain the baseline for explicit
recovery; destruction closes the descriptor without entering a namespace.

Local full build/CTest passes **69/69 groups**. Selected native CTest passes
**36/36 on both Linux and FreeBSD**, with reports in the existing scratch trees'
`build/ntp-network-identity-results.xml`. Explicit Linux root execution of
`process_namespaces_test --gtest_brief=1` passes **10/10, without skips**. Four
new cases cover invalid/borrowed input, baseline lifetime after closing the
original process directory, wrong descriptor kinds, exited-child refusal and
post-capture child-only namespace drift. Repeated drift checks refuse without
refresh, while the original namespace still matches and the child remains live
until released/reaped. No parent namespace entry, sockets, interfaces or daemon
are involved in this negative fixture. FreeBSD passes **3/3 refusal cases**;
there is no native Linux namespace functionality on that platform.

All three Linux privileged systemd fixture modes pass again, including real
chronyd with clock denial, private-network stratum-8 readiness, zero-probe wrong-
port refusal, mask loss, process replacement and explicit stop/restart cleanup.
Those are live regressions, not a chronyd namespace-migration injection: drift
injection is in the shared helper's disposable-child test. Fixture masks/units,
daemons and the staged executable directory are removed; normal timesyncd stays
active and chrony inactive. No clocks, normal service settings, LAN/management
interfaces or Proxmox changes.

This closes observed namespace-object continuity after capture only. Intended
initial namespace policy, socket-creation namespace (which can differ from the
process's current namespace), per-reply attribution, exclusive endpoints,
continuous move-away-and-back fencing, normal registration and durable recovery
remain open. No per-plugin dangd runtime code or public plugin ABI extension.

The subsequent full native builds also pass, followed by **75/75 CTest groups
on Linux** and **72/72 on FreeBSD**. Reports are retained in the same scratch
trees as `build/ntp-network-full-results.xml`. Existing Linux RIB copy/initializer
warnings were observed outside this change; no new namespace-helper warning was
reported. The namespace descriptor intentionally keeps its object/resources
alive until token release; it is not an endpoint reservation.
