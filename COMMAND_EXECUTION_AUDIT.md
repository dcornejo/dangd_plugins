<!-- Copyright 2026 David Cornejo -->
<!-- SPDX-License-Identifier: Apache-2.0 -->

# Production command-execution audit

This audit tracks operating-system work performed by spawning command-line
programs from production plugin code. Test harnesses, packaging scripts, and
operator examples are inventoried separately because they do not execute in a
loaded dangd provider. The required end state is a programmatic library,
kernel, socket, or daemon API wherever one exists. An unavoidable process
fallback must use fixed validated argv without a shell and retain explicit
failure and rollback tests.

## Current production findings

RFC 9249 development now additionally has a shared process-descriptor helper
(`plugins/common/process_descriptor.cc`): Linux pidfd_send_signal and FreeBSD
pdkill plus bounded native exit observation. It does not spawn commands, signal
numeric PIDs, adopt services or replace the existing RFC 7317 lifecycle path.
Disposable-process tests pass on Linux/FreeBSD; ntpd launch/readiness and the
production RFC 9249 service adapter remain gated.

Development also has `plugins/common/process_launch.cc`, which launches a
caller-validated ELF descriptor via clone3/pdfork and native descriptor-based
exec rather than a service CLI/shell wrapper. Atomic process references remove
assumptions about dangd SIGCHLD handling. Environment, inherited fds and signal
state are sanitized, but executable allowlisting, privilege confinement and
daemon readiness remain caller responsibilities. Linux/FreeBSD fixture tests
pass; no ntpd is started and production lifecycle paths are unchanged.

`ProcessTimeService` now composes that launcher with explicit native stop and
`plugins/common/process_release.cc` descriptor-based reap/close after observed
exit. It never invokes a service CLI, adopts a host daemon or escalates stop
automatically. Seven harmless-child tests pass on each Linux/FreeBSD host;
deployment trust/confinement and actual NTP adapter activation remain gated.
FreeBSD deployment preparation now builds fixed -n/-c/-p/-f argv and retains
the checked executable via shared trusted-path helpers, without executing it.
This is not clock isolation or a production daemon allowlist; actual activation
remains gated. Chrony path preflight also rejects embedded-NUL truncation.
The shared launcher now optionally attaches through a retained FreeBSD jail
descriptor, with both clock grants checked before fork and again before exec.
The native fixture test creates/removes only its own network-disabled jail;
no service CLI or clock-setting call is used. This is not a general sandbox
or validation of actual NTP endpoint isolation/production activation.
The subsequent explicit FreeBSD live harness now creates a private loopback-only
VNET via native jail APIs/ioctls and runs base ntpd/probes through retained
executable and jail descriptors. Apply/rollback and recovery tests pass without
shell wrappers or management-interface changes. Production ABI activation is
still disabled; the shared-root jail is not a complete filesystem sandbox.
The explicit ordered ntpd action adapter now composes that tested lifecycle
with the plugin's NativeAdapter action contract, retaining one native before-
image and exact checkpoint bindings. Chrony also freezes candidate images and
refuses copied checkpoints. No new command spawning or service CLI is added;
production deployment lifetime and operational-query wiring remain gated.
The plugin-local ntpd deployment context now serializes prepared leases and
retains its supplied lifecycle/checkpoints across release and explicit recovery.
It invokes only existing native adapters and lifecycle APIs, never a shell or
service CLI. Native unit tests pass on both platforms; actual FreeBSD private-
VNET completion/release/recovery and observed shutdown pass. Production module
registration and semantic queries remain gated.
The context now pins caller-defined native dependency storage and orders
lifecycle destruction before that storage. This adds no process creation or
shell/service invocation. Generic ABI v10 now supplies terminal outcomes, and
explicit loaded-owner tests pass with injected and real FreeBSD lifecycles.
Ordinary production registration remains gated rather than using hidden
plugin-specific host behavior. Reusable native owner construction now pins
executable/child storage and confinement/probe lifetime through existing native
APIs. Its shared jail preflight uses read-only native jail syscalls without fork
or policy mutation. Construction never starts/probes a daemon; explicit actions
use the existing pinned foreground launcher. No shell/service CLI is added.
The loaded fixture can now construct that native bundle itself from retained
confinement/probe policy. Real FreeBSD callbacks and readiness-failure recovery
pass, with no activation/probe during initialization. Its policy registration
controls exist only in the separate test module, not dangd or the ordinary
module. All execution remains through native descriptor/jail APIs; no new CLI
spawning or shell path is introduced.
Production host discipline now has an explicit FreeBSD policy role and read-only
authority admission, separate from denied-clock test isolation. Root/jail state
is checked through native APIs; no new CLI or direct time-setting API is added.
The constructor does not stop/adopt OS daemons. Actual host-agent ownership
integration remains gated, and lab tests always refuse host admission.
The shared native clock-agent veto now reads bounded FreeBSD process records
through sysctl and checks jailed candidates using the existing denied-clock
preflight. It never invokes ps/service/pgrep, signals a PID or changes a clock.
Tests verify real denied-jail ntpd exclusion without stopping normal host agents.
This snapshot is not persistent OS-service or endpoint exclusion authority.
The shared resource lease now uses native trusted-directory/file descriptors
and nonblocking flock, without creation/write/unlink or CLI calls. FreeBSD host
construction retains it through the existing resource owner and rechecks identity
before activation. It is advisory/cooperative, not a fence against unrelated
services or privileged replacement. No global lab authority file is provisioned.
Native UDP ownership inspection uses pdgetpid and bounded KERN_PROC_FILEDESC
sysctl records, without sockstat/netstat or numeric-PID signals. The owned ntpd
constructor checks its child's binding before/after the namespace probe within
one readiness budget. This adds binding provenance, not endpoint exclusivity.
Retained host admission and cooperative lease identity now bracket full
activation/readiness through AuthorityTimeService. The callback contract is
read-only, bounded and non-reentrant; it never authorizes shell-based takeover.
Observation/explicit stop remains possible after revocation. This composition
adds no process boundary or OS-service restart fence.
Controller-level revoked-authority regressions now exercise actual scratch
file/lease I/O, including permission loss during injected readiness and explicit
repair/retry. They spawn no command programs or real daemon and do not change
normal host service policy. Restored bytes do not discharge an unmet service-
activity obligation.
Known-clock-agent checks now repeat around activation through native FreeBSD
process snapshots. An owned-child exemption is derived from a live procdesc with
pdgetpid, never from a process-name whitelist or unchecked numeric PID. Other
processes remain in the veto, and inspection never signals their PID or invokes
ps/pgrep/service. Normal rc services and restart policy are not modified.
The shared Linux start-inhibition reader uses GetUnitFileState and Unit
ActiveState/LoadState through native D-Bus. It is read-only and never invokes
systemctl or masks real services. A separate explicit native test uses the
manager's MaskUnitFiles/UnmaskUnitFiles/Reload API on its unique absent test name;
StartUnit is refused by its persistent mask and no daemon executable exists.
Mask removal is verified. This primitive is not yet used by ordinary NTP bootstrap.
An explicit provider-local Linux NTP authority-service factory now composes the
native reader with retained host admission and a frozen reviewed competing-unit
set. One remaining budget is shared across the scan/native method calls. It
introduces no command boundary or automatic takeover, and is not called by
ordinary module registration. Native tests use real disposable masks and injected
activity; no clock daemon is started. Process/endpoint authority remains separate.
The explicit unit-bound Linux factory now derives native lifecycle calls from
the owned-unit name and verifies Unit.Id around operations, without CLI lookups
or name-based process signaling. Native tests use one unique runtime oneshot
definition invoking /usr/bin/true through systemd (no shell), with CAP_SYS_TIME
excluded, plus its alias. Native manager jobs stop it before exact test files
are removed. This intentional managed-service execution is not a configuration
command helper, and it does not attest chronyd executable/process/readiness.
The explicit verified chrony factory now checks root-owned deployment files and
structured systemd policy/argv before activation, then uses pidfd/proc metadata
for executable/argv/UID snapshots and rechecks MainPID. No ps/pgrep or service
command is invoked, and only native systemd lifecycle APIs may change activity.
The native refusal test uses a real scratch wrapper and rejects the existing
non-clock oneshot before start. An optional root-only real-daemon fixture now
starts/attests/stops a private extracted chronyd using Type=exec (explicitly
selected, not an automatic notify fallback), -x and no CAP_SYS_TIME. No package
service scripts or normal clock units run; only native manager operations change
activity. The test has no NTP listener/upstream source and uses private control
paths. Execution snapshots are not retained process ownership/readiness, and
ordinary registration remains separately gated.
The opt-in --chronyd-readiness fixture additionally uses systemd PrivateNetwork,
read-only proc namespace descriptors, setns in a joined worker and native UDP
queries; it never invokes ip/nsenter/chronyc or a shell. Only disposable loopback
is used. This helper is test-only, not production endpoint ownership/readiness
authority or automatic host network configuration.
The explicit owning ready-chrony factory now places native mask admission around
the complete verified lifecycle/probe/final-observation chain. It neither spawns
helpers nor supplies a guessed endpoint probe; trusted bootstrap must provide
retained endpoint authority. Native tests remove only the disposable mask after
a valid NTP reply, exercise refusal and explicit stop, then restore it for a
successful restart. Inactive cleanup keeps canonical-unit checks without stale
configuration preflight. No normal service or host-clock mutation is introduced.
Credential hardening adds only a bounded shared parser to the existing
pidfd/proc read path, checking four UID/GID slots and exact supplementary groups.
It never invokes id/getent/ps or an account lookup helper. Seven portable cases,
67 local groups and 32 selected groups per Linux/FreeBSD pass (2026-12-03).
Explicit Linux live tests attest UID/GID 0 with no supplementary groups and
reject wrong UID/GID or nonempty group policies. All operations remain native
reads; no shell-based identity lookup or dangd provider awareness was added.
Namespace follow-up uses only openat/fstat/fstatfs/ioctl to compare genuine
procfs user/active-PID namespace handles with the trusted inspector. No production
setns/unshare, process creation or nsenter/readlink command is used. All 68 local
groups and 33 selected groups per native OS pass; Linux's explicit root namespace
suite passes six cases without skips, and live fence/readiness modes still pass.
Test children alone create private namespaces; pipes release/reap them. This is
relative snapshot evidence, not initial-host provenance or retained authority.
Service membership follow-up reads ControlGroup through native D-Bus and a
bounded cgroup-v2 record through the retained proc directory; it invokes no
systemctl/ps/account helper and performs no process migration or cgroup write.
The expected path comes from bracketing manager metadata, never unit-name string
construction. Six parser and two composition regressions, 69 local groups and
34 selected groups per native OS pass. All three Linux live modes retain exact
cgroup refusal, private readiness and cleanup. Path equality is not retained
kernel cgroup identity, compatible namespace-view provenance or endpoint fencing.
Retained-process follow-up keeps pidfd/proc/executable descriptors in an owning
token and revalidates that same process through readiness/final observation.
Exit polling never signals, reaps, migrates or relaunches the process; cleanup
requires manager inactivity plus original-process exit. Token destruction closes
descriptors only. Linux live replacement of the disposable clock-denied service
after a valid reply refuses acknowledgement/further probing until explicit stop
and fresh start. Eighteen verifier cases pass per OS with 69 local/34 selected
native groups; ordinary services/clocks/networks are unchanged. Retained cgroup/
endpoint authority, initial association and continuous execution fencing stay open.
Retained-cgroup follow-up opens genuine cgroup-v2 directory and reader namespace
handles, then rechecks device/inode/kind identity around membership inspection.
It performs no production cgroup write, migration, controller change or command
invocation. Explicit Linux root tests alone create/delete unique empty cgroups
and unshare only a child's cgroup namespace; all ten cases pass without skips.
Default unprivileged CTest skips those three root-only cases. FreeBSD/macOS pass
eight parser/refusal cases; 69 local/34 per-native-OS groups and all three Linux
live fixture modes pass. Initial association, continuous migration fencing and
endpoint attribution/exclusivity remain independent requirements.
Shared UDP inspection now supports Linux through bounded genuine pidfd fdinfo,
native fd enumeration, pidfd_getfd and socket type/domain/protocol/name queries.
No readlink/ss/netstat/lsof helper, /proc/net/udp fallback, socket-data read or
shared-status-flag mutation occurs. Permission/churn/exit/identity failures refuse
and clear output. Temporary duplicate references briefly extend file/socket
lifetimes, then close before return. Explicit child-only loopback suites pass
5/5 on Linux and 4/4 on FreeBSD, including Linux observer capability loss with
no account/sysctl/service change. All children are reaped. Local 69 and selected
native 36/36 groups pass. Verified Linux readiness now uses the retained identity's
optional UDP capability around its mandatory trusted probe, with full process
checks around each scan. Absent bindings alone may retry; unreadable/unsupported
inspection refuses. One steady-clock budget covers wait/probe/final scan (no
forced preemption of calls); lifecycle/admission retain separate bounds. All 26
verifier cases pass per OS and three clock-denied Linux live modes pass, with
explicit cleanup and no normal-service/clock/network changes. No new command
spawning or core provider awareness. Endpoint reservation, namespace/response
attribution and reuse-port exclusion remain open.

The retained Linux process token additionally pins genuine ns/net identity and
rechecks its type/device/inode before/after process and socket inspection. No
setns/unshare, subprocess, textual link parsing or host setting change is used
by provider code. An explicit root test alone unshares a disposable child's
network namespace; repeated inspection refuses without refreshing the baseline,
and the parent remains in its original namespace. The child is released/reaped.
Linux namespace suite 10/10 and FreeBSD refusal suite 3/3 pass; 69 local and 36
selected groups per native OS pass. Captured namespace continuity does not prove
intended initial context, socket creation namespace, replies or exclusivity.
Full native builds/CTest additionally pass Linux 75/75 and FreeBSD 72/72, with
all three Linux clock-denied live modes passing and test resources removed.

- `example`: no operating-system mutation and no process creation.
- `kea`: no process creation. Configuration, status, leases, hosts,
  statistics, and HA operations use Kea's authenticated control socket.
- `frr`: no process creation. Schema discovery, configuration, operational
  reads, RPCs, and notifications use FRR's native mgmtd socket protocol.
- `ip_management`: no process creation. Linux uses rtnetlink; FreeBSD uses
  interface ioctls and route netlink.
- `vpp`: no process creation. Inventory uses system interfaces and mutations
  use VPP's generated VAPI client.
- `system`: restart and shutdown request an orderly transition through the
  documented PID 1 signal interface on each platform: systemd real-time
  signals on Linux and init signals on FreeBSD. The existing explicit
  deployment guard remains. Linux NTP service control now calls the systemd
  manager over sd-bus, subscribes before enqueueing the unit job, correlates
  its object path with `JobRemoved`, and accepts only the `done` result under a
  bounded timeout. The shared `plugins/common/systemd_unit.cc` helper now also
  checks observed ActiveState and serves RFC 9249's native service boundary;
  disposable-unit tests cover start/reload/stop and failed starts. FreeBSD base ntpd exposes no service-manager socket or
  library API; its documented lifecycle boundary is service(8) and rc.d. The
  provider therefore uses `posix_spawn(3)` with the absolute
  `/usr/sbin/service` path and the fixed argv `ntpd onerestart` or
  `ntpd onestop`. It never constructs or invokes a shell command.
- `rib`: no process creation. Linux and FreeBSD production mutation construct
  bounded route-netlink requests, resolve interfaces to native indexes, and
  wait for the matching kernel acknowledgement under a receive timeout.
  Kernel rejection is returned as the transaction failure and completed work
  is still compensated in reverse order. The argv builders remain only as
  deterministic unit-test adapters; production executes neither `ip(8)` nor
  `route(8)`. FreeBSD interface-only routes now use `RTA_OIF` directly and no
  longer require a local address on the selected interface.

## Ordered remediation

1. [x] Replace Linux RIB mutation with bounded rtnetlink requests and
   correlated kernel acknowledgements while preserving action ordering, error
   attribution, and reverse compensation.
2. [x] Replace FreeBSD RIB mutation with bounded route-netlink requests and
   correlated acknowledgements. The installed ABI expresses destinations,
   FIBs, gateways, interface indexes, and preference for the complete supported
   slice, so no routing-socket fallback is required. Native VNET tests cover
   IPv4, IPv6, interface-only mutation on an unnumbered interface, plugin
   integration, deletion, and attributed preflight rejection.
3. [x] Replace Linux NTP service control with the systemd D-Bus manager API.
   The provider uses `ReloadOrRestartUnit` when enabled and `StopUnit` when
   disabled, waits for the correlated completion signal, and propagates both
   method and job-result failures. The lifecycle test restores chrony's exact
   initial active state. This does not change the documented requirement for
   exclusive ownership and migration when the future RFC 9249 plugin arrives.
4. [x] Inspect FreeBSD's base ntpd service boundary and replace `std::system()`.
   FreeBSD provides service(8) and rc.d as the documented stable lifecycle
   interface, not a service-manager library or socket API. The narrow fallback
   now executes only the absolute path and fixed argv described above, reports
   spawn, wait, exit-status, and signal failures, and is covered by status
   interpretation and live start/stop/restore tests.
5. [x] Re-run the source scan and native Linux/FreeBSD suites after the final
   removal. The production scan finds no shell execution and exactly one
   process boundary: the documented FreeBSD service(8) fallback above. The
   complete suites pass on Linux and FreeBSD, including native route and NTP
   lifecycle tests. The production plugin command-execution audit is complete.

Core dangd worker supervision is outside this plugin audit: it intentionally
uses `posix_spawn(3)` as the programmatic process API for privilege and crash
isolation, not to perform a plugin's operating-system configuration work.
