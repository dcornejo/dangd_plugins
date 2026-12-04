<!-- Copyright 2026 David Cornejo -->
<!-- SPDX-License-Identifier: Apache-2.0 -->

# RFC 9249 NTP plugin

## Exact-child UDP binding readiness

The reusable FreeBSD owner now checks native socket metadata before invoking
the supplied namespace probe and again after its response. `pdgetpid` binds the
query to the launched procdesc, not an inferred PID; liveness brackets the
bounded `KERN_PROC_FILEDESC` snapshot. Packed records are safely unpacked as in
[FreeBSD's native descriptor inspector](https://github.com/freebsd/freebsd-src/blob/main/lib/libutil/kinfo_getfile.c),
with allocation limits and finite growth retries. Errors fail closed without
stale output. Linux inspection remains unsupported and refuses authority.

Exec can precede binding, so activation waits for a matching socket using one
readiness deadline, then passes only the remaining budget to the probe. Exact
loopback or same-family wildcard at the expected port qualifies. Construction
still never starts or probes. Failed readiness can leave the owned child live;
normal explicit transaction compensation/recovery must stop it, not relaunch it
automatically. The dependency anchor pins child/probe storage without a cycle.

A binding is not proof of exclusive ownership or attribution of each UDP reply.
Caller policy must still isolate/reserve the endpoint; SO_REUSEPORT, other OS
services and future restarts are not fenced by a snapshot. This adds no dangd
special case or new host contract and does not enable ordinary activation.

## Linux persistent service-start inhibition foundation

The shared `SystemdUnitStartInhibited(unit, error)` helper uses native systemd
D-Bus, never systemctl or shell commands. For each exact competing `.service`
name it requires `GetUnitFileState=masked`, stable `ActiveState=inactive/failed`
and `LoadState=masked`, then reads file-mask state again. The loaded-state check
rejects an on-disk mask whose manager still caches a startable definition.
`disabled` is not a mask; `masked-runtime` is refused because it does not survive
reboot. Missing, unknown, active or transitional states fail closed. Public pure
policy predicates can also be tested on FreeBSD; the native reader is Linux only.

This is an admission building block, not an automatic takeover or a registered
Linux NTP owner. The operator must separately establish persistent masks for
the complete competing-unit/alias set and ensure the dedicated owned service is
not masked. The helper never stops, masks/unmasks, reloads or repairs services.
Native mask inspection now shares one five-second default budget across all
D-Bus calls; this is not atomic, and connection/kernel delays are not preemptible.
Provider admission must repeat checks and retain process/
clock/endpoint authority independently. A privileged unmask, another unit or
manager, direct executable launch or lingering processes can bypass named-unit
start inhibition; no claim of global clock-agent absence follows.

The explicit root-only `systemd_fence_native_test` creates a unique absent
`dangd-clock-fence-native-test-<pid>.service` mask through
[systemd's documented D-Bus API](https://github.com/systemd/systemd/blob/main/man/org.freedesktop.systemd1.xml).
It tests runtime refusal, persistent admission, native `StartUnit` rejection
with `UnitMasked`, and admission revocation after unmask. It removes its own
mask links and reloads manager definitions; it never supplies an executable or
starts a clock daemon. It refuses pre-existing names and is excluded from CTest.
No normal NTP service is changed. Ordinary production NTP registration, complete
unit-set inventory and equivalent FreeBSD rc-service fencing remain TODO work.

### Explicit Linux NTP policy composition

`CreateSystemdAuthorityTimeService` now connects the native reader to the retained
activation guard. Supply a trusted lifecycle/readiness object plus
`SystemdTimeAuthorityPolicy`: exact owned-unit name, 1..16 reviewed distinct
competing service names, a strong authority lifetime owner, a read-only
additional host-authority verifier, and a 1..30000 ms budget (default 5000).
Empty, duplicate, unsafe or literally self-conflicting sets refuse construction
without callbacks. No distribution unit names, aliases or hidden defaults are
inferred. The factory is explicit and unavailable on FreeBSD; ordinary module
initialization still does not register a production Linux owner.

The factory freezes the unit list and retains callback dependencies. Each
admission invocation checks additional authority, scans every reviewed unit in
one remaining budget, then rechecks authority. Late replies cannot grant
admission and no further unit is queried after expiry; arbitrary callbacks and
kernel scheduling cannot be forcibly interrupted. The outer activation guard
performs this before start and after successful readiness. Missing masks block
the lifecycle; mask loss during delegated activity refuses acknowledgement
without implicit stop/retry. Observation/explicit stop remains available after
revocation. The constructor never queries the bus, invokes admission or starts
the supplied lifecycle.

The additional verifier must independently establish process, clock, endpoint
and cooperative lease authority. The owned-unit string prevents literal
self-conflict; it does not prove a supplied TimeService operates that unit.
Bootstrap/lifecycle validation must bind the exact service/process and readiness,
review aliases and migrate normal services administratively. Never treat a
successful mask scan as complete host authority. Native tests use real disposable
masks but injected in-memory activity and additional admission, not a live chrony
owner, successful host discipline or production activation. No dangd runtime or
generic plugin contract changes are involved.

### Canonical unit-bound native lifecycle

`CreateUnitBoundSystemdAuthorityTimeService(policy, error)` is the stricter
alternative to supplying an arbitrary lifecycle. It constructs native
observation/start/stop calls from the policy's frozen `owned_unit`, then attaches
the existing retained admission guard. Construction remains nonmutating and
callback-free, and unsupported platforms refuse. The existing injection factory
is retained for trusted composition/tests; merely supplying its name still does
not bind an arbitrary TimeService to that unit.

The shared `SystemdCanonicalService` reader retrieves
[systemd's primary unit identity (`Unit.Id`)](https://github.com/systemd/systemd/blob/main/man/org.freedesktop.systemd1.xml).
The bound lifecycle requires identity equal to the declared name before and
after observation or change. An alias that resolves to another primary name
cannot observe/start/stop it through this factory. Failed observation clears
activity output; an identity change after a mutation refuses acknowledgement but
never retries, undoes or adopts the redirected unit automatically. Explicit stop
after clock-admission revocation remains allowed only while canonical identity
still matches. If identity itself changes, cleanup must fail rather than stop an
unrelated service; operator resolution is required.

Canonical checks are boundary snapshots, not atomic name-remapping protection,
an executable/PID handle, definition/argv/credential validation or NTP readiness.
The lifecycle acknowledges systemd job/activity state only. The admission timeout
covers mask scans; identity queries/jobs retain existing native method/job bounds,
not one aggregate activation deadline. Production owner registration, trusted
chronyd validation, readiness/operational readback, full alias/competitor policy
and equivalent FreeBSD fencing remain separate gates.

The root-only Linux native test temporarily installs one uniquely named oneshot
running `/usr/bin/true`, denies CAP_SYS_TIME, and creates its alias. It proves
real start/activity/stop, alias refusal without stopping the canonical unit,
cleanup after admission revocation and removal of all test-owned files/masks.
It does not start chronyd, adjust a clock or modify normal NTP units. Portable
injected-operation tests additionally cover remapping during observation/change,
stale-output refusal, no implicit retry and construction/destructor lifetime.

### Verified chrony execution composition

`CreateNativeVerifiedChronyTimeService(execution, authority, error)` adds a
read-only execution verifier inside the retained admission guard, over the native
canonical-unit lifecycle. Both policies must name the same unit. Construction
validates inputs but never queries files, the bus or admission. Specify exact
normalized deployment root, executable and unit-definition paths; no arbitrary
commands or model-derived overrides are accepted.

`ChronyClockMode::kClockDenied` requires `-x` and no CAP_SYS_TIME in the unit's
bounding set. Explicit `kHostDiscipline` omits `-x` and requires that capability;
successful host admission is still mandatory and was not exercised on lab hosts.
Both use fixed `-n -u root -f <root>/main.conf`, Restart=no,
NoNewPrivileges=yes, root/empty User and Group, and no auxiliary commands,
drop-ins, environment, filesystem or privileged-command overrides. Unknown
modes and extra/mismatched commands refuse without echoing arguments/secrets.
This strict root execution profile is an initial supported policy, not a claim
that every distribution's default chrony unit or privilege-drop mode is supported.
`ChronyUnitType::kNotify` remains the default and requires Type=notify. Explicit
`kExec` requires Type=exec for foreground builds without systemd notification
support (including the tested Debian 4.6.1 package). There is no automatic
fallback to exec/simple/forking. Exec completion only confirms successful
execution; neither selection is an NTP readiness or semantic readback probe.

Before active observation/start the verifier checks root-owned directory/executable/
definition trust and the restricted deployment-local wrapper/managed file tree.
Host mode forbids temporary ancestors; denied-clock mode permits explicit test
scratch ancestors. Both use restricted wrapper grammar; that grammar alone does
not deny clock privileges. Active observation/start then verifies the live
MainPID's executable inode, exact argv and credential snapshot via the pidfd/proc
reader. It also compares user/active-PID namespace handles with the trusted
inspector thread, checks exact unified cgroup membership against the service's
reported ControlGroup, and requires unchanged MainPID/cgroup metadata after
inspection. Failed observation clears activity. Post-start refusal may leave the
service active and needs explicit compensation, never implicit retry/undo.
Stop bypasses stale execution/file checks but keeps independent canonical-unit
identity and retained-process exit requirements so cleanup cannot silently
redirect to another unit or discard a live original process.
Inactive observations likewise use that independent canonical lifecycle and,
when a process token exists, require exit of the original retained process;
they never pretend unknown/transitional activity is inactive, but no longer
require stale configuration/execution inputs to confirm an observed stop.

Execution metadata remains snapshot attestation; the factory now retains the
process instance, not complete authority or an atomic fence against privileged
file replacement or same-process re-exec. Inspector namespace provenance,
mount/network namespace and retained cgroup identity/migration fencing,
actual clock capability behavior, production NTP readiness,
configuration acceptance/readback and crash recovery remain separate work.
Inspection callbacks must be bounded by deployment policy; the admission scan
budget does not preempt arbitrary callbacks or cover all execution/job calls.
Ordinary module registration still does not create this owner. Native Linux
validation now starts, attests and stops a private real chronyd with Type=exec,
-x and CAP_SYS_TIME excluded. It also refuses observation after wrapper tampering
while permitting exact explicit stop. This is execution evidence, not protocol
readiness or proof of successful host discipline. Eight portable cases pass per
Linux/FreeBSD; the native factory still refuses on FreeBSD.

The root-only, opt-in `systemd_fence_native_test --chronyd /trusted/path/chronyd`
uses a root-owned private executable, unique runtime unit/masks/configuration,
port 0 (no NTP listener), cmdport 0 and a private Unix control socket. Extract a
package without installing/running its service scripts, then place its binary
on a trusted executable filesystem; /run may be mounted noexec. Do not run the
older normal-service migration fixture to reproduce this isolated test. The
fixture removes only its own artifacts and retains configuration on uncertain
stop/cleanup for explicit recovery. Its additional authority callback is a test
stub, not a production inventory of competing host clock agents.

`systemd_fence_native_test --chronyd-readiness /trusted/path/chronyd` adds an
isolated live protocol test: the disposable unit has PrivateNetwork=yes, with
only loopback, port 123 and a local stratum-8 reference (no upstream sources).
A joined probe worker enters the service's distinct network namespace; the main
test thread never changes namespace. MainPID snapshots and the verified
lifecycle bracket the exchange. Bounded probe retries allow asynchronous UDP
binding after Type=exec. A wrong-port readiness failure leaves activity intact
until explicit stop; a later restart and correlated stratum-8 response pass.
The existing wrapper-revocation/explicit-stop test then runs before cleanup.

The fixture now uses the explicit owning ready-chrony factory described below.
Its namespace/probe helper is not installed in the provider. It does not add
production UDP responder attribution, exclusive endpoint ownership or retained
process/namespace authority.
A local reference can report synchronized wire fields even with clock discipline
denied; neither the reply nor stratum 8 proves external time accuracy. Full
semantic configuration readback and ordinary production registration remain open.

### Owned readiness inside retained admission

`CreateReadyTimeService(lifecycle, policy, probe, error)` owns its lifecycle and
copies a loopback endpoint/port/1..30000ms policy plus a mandatory probe. It only
validates at construction; no files, bus, probe, lifecycle or authority callback
is consulted. The borrowing decorator is destroyed before the owned lifecycle;
destruction never stops, probes or compensates. Callback dependencies must remain
independently valid throughout operations.

`CreateNativeReadyChronyTimeService(execution, authority, readiness, probe,
error)` assembles one outer systemd authority guard over owned readiness over
verified canonical lifecycle. Each activation checks admission, performs verified
start and active observation, invokes the trusted probe, rechecks active process
identity, then rechecks admission. Even a valid response cannot acknowledge a
revoked competitor mask or additional host authority. A failed post-check may
leave a daemon active; no implicit stop/retry occurs. Further starts refuse
before probing. Explicit stop bypasses admission and execution-input preflight,
then confirms canonical inactivity without requiring a valid old wrapper.

The probe is mandatory and has no guessed/default responder: trusted bootstrap
must retain/check exclusive endpoint, process and namespace authority itself.
This factory supplies composition/order, not those missing native ownership
mechanisms. Admission scan, lifecycle calls and probe budgets are separate, not
one end-to-end deadline. Ordinary module registration does not create this owner.
Native construction is Linux-only; portable owning readiness and refusal/order
tests run on both Linux and FreeBSD. Ten execution-verifier and twelve readiness
cases pass per OS. The isolated native fixture proves mask loss after an actual
reply refuses success, stop after revocation works, restored admission permits
restart, and tampered-wrapper stop/inactive confirmation succeeds. No successful
host discipline or production-readiness claim follows.

### Credential hardening validated natively (2026-12-03)

The shared `ValidateLinuxProcCredentials` helper requires exactly one Uid, Gid
and Groups record in a bounded Linux proc-status snapshot. All four UID/GID
slots must match explicit numeric policy; supplementary groups must match an
exact set, including the empty set when explicitly selected. Observed ordering
is normalized; duplicates, signed/overflow/malformed fields, missing records,
oversized snapshots and noncanonical expected sets refuse without echoing data.
It performs no process, account-database or operating-system I/O.

The native chronyd inspector is wired to this helper. The strict root profile
uses UID/GID 0 and no supplementary groups, not inherited arbitrary privileges.
The Linux-only fixture now checks positive live credentials and refusal of wrong
UID/GID and nonempty supplementary policies. The first live run correctly
refused the staged {0} expectation: primary GID 0 does not imply a supplementary
Groups entry. The corrected exact-empty profile and a dedicated regression now
pass. Seven grammar cases, all 67 local groups and 32 selected groups per Linux/
FreeBSD pass. Linux also passes actual clock-denied chronyd execution and private
network readiness/failure/cleanup checks; FreeBSD reruns the parser portably, not
Linux proc inspection. See VALIDATION.md for the exact scope and cleanup.

These remain snapshots: credential changes/re-exec after inspection, retained
process identity, PID/user/network namespace and cgroup authority, exclusive
endpoint ownership and normal registration are separate gates. Do not promote
this change to a production-readiness claim.

### User/PID namespace snapshots (2026-12-03)

The shared `ValidateLinuxProcessNamespaces` helper compares open user and active
PID namespace handles beneath genuine procfs process directories. It verifies
namespace kinds through `NS_GET_NSTYPE` and compares device/inode identity,
without parsing link text or invoking nsenter/readlink commands. Wrong descriptor
types, missing metadata and either mismatch fail closed. Borrowed descriptors
are not closed; temporary namespace handles are released on every path.

The explicit native Linux root profile now requires equality with the inspecting
thread's namespaces, in addition to its credential checks. The trusted provider
must establish the inspector's intended host context; matching two processes in
an arbitrary container is not host provenance. `ns/pid` is used rather than
`pid_for_children`, which may describe a future child's namespace. Private network
namespaces remain independent, so clock-denied loopback readiness still works.

All 68 local groups and 33 selected groups per Linux/FreeBSD pass. The explicit
Linux root run passes all six namespace cases without skips, including actual
different-user and different-active-PID child namespaces. FreeBSD/macOS verify
unsupported-platform refusal only, not Linux namespace semantics. The three
Linux live fence modes still pass with cleanup. This closes relative namespace
snapshot validation, not retained process/cgroup/endpoint authority or production
registration. Mount/network identity and semantic readback remain separate gates.

### Exact service-cgroup snapshots (2026-12-03)

The shared native systemd reader now supplies the Service interface's ControlGroup
alongside MainPID. `ChronyExecutionChecks::process(pid, control_group, error)` now
returns an owning process-identity token bound to that exact manager snapshot.
The native process inspector reads
the pinned proc directory's cgroup record and uses the common pure
`ValidateLinuxUnifiedCgroup` parser. The final snapshot must preserve both the
positive MainPID and the cgroup path. A live PID with missing/root/noncanonical
manager metadata refuses before the process callback; inactive services may have
an empty ControlGroup and explicit cleanup bypasses stale process metadata.

The supported profile requires a single unified `0::/path` record, with at most
one terminal LF and an exact non-root canonical ASCII path (maximum 4096 bytes).
It rejects cgroup v1/hybrid, duplicates, unknown records, traversal, whitespace,
escapes and ancestor/descendant/prefix matches. Delegated service subgroups and
other cgroup naming forms are not silently accepted; they require an explicit
future policy. Parser diagnostics never echo snapshot contents or expected paths.

The manager and inspector must have compatible cgroup namespace views, established
by the trusted provider. Equal strings do not pin a kernel cgroup ID, prevent
process migration or path recreation, establish initial-host context, fence all
competing processes or prove endpoint ownership. These remain snapshots.

Six portable parser cases and two additional verifier cases pass, with 69 local
groups and 34 selected groups per Linux/FreeBSD. Linux live fixtures attest the
actual daemon's exact service cgroup and reject empty/root/descendant/unrelated
policies without moving/stopping it. Default, real clock-denied and private-net
readiness modes pass with cleanup. FreeBSD tests grammar/composition only, not
native Linux cgroup behavior. No new dangd runtime dependency or ABI change.

### Retained process identity through readiness (2026-12-03)

The shared `native::ProcessIdentity` contract owns its process/dependency storage,
revalidates frozen identity with `Verify`, and separately observes original-process
exit with `Exited`. It never adopts/restarts/stops/reaps a process. Calls and
destruction are serialized; destruction releases descriptors, not service state.
The process-capture callback returns this owning token rather than a boolean.

`PinChronyProcess` retains the original Linux pidfd, proc directory and trusted
executable descriptor. Later verification reuses those handles, checks the named
executable still matches the retained inode, and revalidates argv, credentials,
namespace/cgroup snapshots and liveness. The one-shot `ValidateChronyProcess`
compatibility helper remains a transient inspection; it is not a retained owner.

The explicit verified factory captures at first successful active inspection,
then holds that token across repeated observation/start calls, the readiness
probe and final observation. It cannot silently capture a replacement after a
held-token failure. Further starts validate the held token before delegating;
post-probe replacement refuses acknowledgement and leaves the replacement for
explicit canonical-unit compensation. Stop/inactive release requires both
independently observed service inactivity and exit of the original process.
Unknown state or a still-live retained process keeps the token and refuses.
An acknowledged inactive/exit boundary permits a later fresh capture. Destruction
does not stop a live daemon: registered ownership/unload policy remains required.

The verifier now passes 18 cases on Linux and FreeBSD, with 69 local groups and
34 selected groups per native OS. Three Linux live modes pass; a test-only exact
unit stop/start after a valid private-network reply demonstrates replacement
refusal, blocked reprobe, explicit compensation and fresh-identity restart.
Original retained handles also refuse after exit without a new PID lookup.
FreeBSD tests token composition through injected identities, not Linux pidfds.

This closes process-instance continuity within one verifier's active period,
not atomic initial manager-to-process association, same-process re-exec or later
credential/namespace changes, retained kernel cgroup identity, endpoint attribution/
exclusivity, ordinary registration or durable recovery. No numeric-PID signaling,
new dangd feature, plugin-specific core behavior or public ABI change is used.

### Retained cgroup directory identity (2026-12-03)

The common `PinLinuxUnifiedCgroup` helper now retains genuine cgroup-v2 root and
leaf directory descriptors and the inspecting thread's cgroup namespace handle.
It validates filesystem type, walks canonical path components with O_NOFOLLOW,
and rechecks open-object device/inode identity. Missing paths, same-path directory
recreation, filesystem-root replacement and reader cgroup namespace drift refuse;
there is no implicit recapture or repair. Destruction closes descriptors only.

The native chronyd process token owns this guard for the same active period as
its pidfd and brackets membership inspection with verification. This adds kernel
object continuity to the earlier path snapshot. It does not prove the initial
manager-to-process/cgroup association or initial manager/reader view mapping,
prevent a process from migrating between observations, fence privileged actors,
or attribute/exclusively reserve NTP endpoints. Those gates remain open.

Linux's explicit root cgroup suite passes ten cases without skips, including
recreation of a uniquely owned empty cgroup and cgroup namespace change only in
a disposable child. No process is moved and no controller setting is changed.
The three root-only cases skip in unprivileged CTest; FreeBSD/macOS run eight
portable parser/invalid-policy/unsupported-path cases. All 69 local groups,
34 selected groups per Linux/FreeBSD and three Linux clock-denied live modes
pass. Empty cgroups, test daemons/units/masks and staged executables are cleaned.
Ordinary services, clocks, management networking and dangd runtime/ABI are unchanged.

### Linux UDP binding provenance foundation (2026-12-03)

The shared `ReadOwnedUdpBindings` helper now supports Linux as well as FreeBSD.
It validates the exact retained pidfd/PID pair through genuine kernel fdinfo,
checks native descriptor type/liveness, enumerates at most 4096 process descriptors,
duplicates them through pidfd_getfd, and queries IPv4/IPv6 UDP local bindings with
native socket APIs. It never reads socket data, changes shared flags or invokes
a shell/readlink/ss/netstat/lsof helper. The fdinfo parser is bounded to 64 KiB,
requires one exact positive Pid record and never echoes contents in diagnostics.

Kernel pidfd_getfd/ptrace inspection permission and a trusted procfs view are
required. Unavailable support, permission denial, descriptor churn, malformed
metadata, a forged PID pair or process exit refuses and clears output; there is
no empty-success or /proc/net/udp fallback. Operators must not weaken a host's
ptrace policy automatically to make this check pass. Descriptor/metadata bounds
are not hard wall-clock preemption of kernel calls. All temporary duplicates
are closed before return, but briefly extend underlying socket/file lifetimes.

Five explicit Linux root cases and four FreeBSD root cases pass with disposable
children binding only IPv4/IPv6 loopback ephemeral ports. They cover actual
binding ownership, wrong ports, forged PID refusal, ordinary-fd refusal, process
exit and borrowed-handle/process preservation. Linux additionally drops only a
disposable observer child's capabilities against a nondumpable fixture child;
inspection must refuse, while the original privileged parent still succeeds.
Default unprivileged CTest skips permission-sensitive socket cases. All 69 local
groups and 36 selected groups per Linux/FreeBSD pass; FreeBSD's real clock-denied
VNET ntpd recovery rerun also passes with complete jail/process cleanup.

This is snapshot provenance, not socket reservation or a retained owner: a child
can close/unbind after duplication, SO_REUSEPORT competitors are not excluded,
and returned addresses carry no network-namespace or reply-attribution token.
The follow-up below couples this utility into explicit verified readiness, not
ordinary production registration. Namespace/response attribution and exclusive
endpoint policy remain explicit TODO gates. No provider-specific dangd runtime
or ABI change.

### Same-process verified readiness (2026-12-04)

`CreateVerifiedReadyChronyTimeService` composes verified lifecycle and readiness.
The native Linux readiness factory uses the same composition: the retained
`ProcessIdentity` supplies UDP snapshots before and after the mandatory caller
probe, with complete manager/process validation around each scan. Unsupported
identity implementations refuse this optional capability by default; there is
no fallback to protocol-only readiness or a freshly captured process.

Successful scans without the requested loopback/wildcard binding may retry to
allow asynchronous socket setup after exec. Permission, churn, exit or metadata
failure refuses immediately. Binding wait, protocol probe and final inspection
share one steady-clock budget; the probe receives only the time remaining.
Late success cannot acknowledge readiness, but kernel calls/callbacks cannot be
forcibly preempted. Lifecycle, final activity and admission checks have separate
bounds. A failed activation can leave the daemon running: explicitly stop and
confirm inactivity/exit before retrying with a fresh identity.

All 26 portable verifier cases pass on Linux and FreeBSD, including unsupported
inspection, startup delay, lost binding, changed metadata and over-budget reply.
Three Linux native fixture modes pass with real chronyd in clock-denied policy;
the private-network readiness mode also proves that a wrong port never invokes
the protocol probe. These are snapshots, not a retained socket lease, exclusive
binding policy or attribution of a reply to that process/network namespace.
Callers still need an independently trusted namespace-aware probe. Ordinary
production registration, semantic readback and durable recovery remain open.

### Retained Linux network namespace continuity (2026-12-04)

The Linux process token now holds a genuine ns/net descriptor for its full
lifetime. The shared `PinLinuxProcessNetworkNamespace` contract compares native
namespace type and device/inode identity to that fixed object, never a refreshed
baseline or textual symlink. Both process verification and UDP inspection check
continuity before and after their work. Unreadable, changed or unsupported
inspection fails closed. Destruction closes the reference only: it does not
enter namespaces, stop the process or perform recovery. A retained handle can
keep namespace resources alive after process exit until explicit token release.

All 10 Linux namespace cases pass with explicit root execution, including a
disposable child changing its own network namespace after capture. Repeated
verification refuses without adopting it; the original namespace remains pinned.
Borrowed-directory closure, wrong descriptor kinds and process exit are covered.
FreeBSD passes three portable/refusal cases; this is not native FreeBSD namespace
support. The inspector's namespace, interfaces and clock are unchanged.

This narrows observed drift only. The caller must establish the intended initial
namespace context; the process may hold sockets created in another namespace.
Migration away and back between checks is not fenced. Reply attribution,
endpoint exclusivity (including reuse-port listeners), semantic readback and
production/durable ownership remain open. No per-plugin dangd behavior or ABI
extension is required.

## Retained activation authority

`AuthorityTimeService` owns a lifecycle/readiness composition and a read-only
authority verifier. Every activation, including a request for an already active
service, checks current authority before delegating and again after successful
readiness. No construction-time success is cached. Missing/refused authority
blocks the start; failure after readiness refuses acknowledgement but never
silently stops or relaunches the child. Observation and explicit stop bypass
admission, while retaining the underlying exact-child safeguards.

The FreeBSD host-clock constructor retains `admit_host_clock` through its
existing dependency owner. Each boundary check verifies the held lease, invokes
admission, then verifies the lease again. Admission must be repeatable, read-only
and bounded; it must check current service-restart/endpoint exclusion policy,
tolerate the deployment's already-running child, and never stop competitors,
repair authority files or change clocks. It must not reenter the deployment
context, whose mutex is held. The provider/operator supplies this policy; this
change does not implement OS-service disablement or continuous fencing.
The native recognized-clock-agent veto now also runs at both activation
boundaries. At the pre-start boundary an empty child record excludes nothing;
after readiness it excludes only the live procdesc-owned process. The native
PID must match the retained launch record, occur exactly once in the host-wide
snapshot and remain live afterward. Forged, partial, missing or exited identity
fails closed. Other ntpd/chronyd/VM clock agents remain subject to the existing
veto and verified jail-clock-denial policy. This does not whitelist an executable
name or a whole jail, disable an rc service, prevent a future restart or detect
custom/renamed clock setters. Administrator admission is still required, and no
successful host-clock activation was exercised on the lab machines.

If authority is revoked during start/readiness, compensation may stop the exact
child. A rollback that must restore an active service remains unresolved until
authority is restored and explicit recovery succeeds. Do not override admission
to make compensation appear successful. Already applied clock corrections are
not reversible. Destructor releases storage only, with no admission or native
operation. Clock-denied test policy still rejects host admission, and ordinary
production registration remains disabled.

The deployment-level regressions exercise this contract with real scratch-file
transactions on Linux and FreeBSD, rather than testing only the guard in
isolation. One revokes admission after installation; the other changes an actual
held lease file's permissions during the readiness callback. Transaction-owned
compensation stops the child and restores bytes, but cannot restore accepted
activity while admission remains denied. It preserves the pending before-image,
dependency owner and advisory lock across prepared-handle release, refuses new
preparation/normal observation/shutdown, and retries without claiming success.
Explicit test/operator repair restores authority; recovery then restores activity,
resolves the obligation and permits shutdown. Neither release nor retry repairs
the lease file or reacquires a replacement lock. These tests use injected service
activity/readiness, not live clock discipline or proof of an OS-service fence.

See [VALIDATION.md](VALIDATION.md) for the current platform evidence and
infrastructure limits, including successful Linux and FreeBSD native
translation/preflight tests following the FreeBSD include fix and recovery.
The latest FreeBSD checkpoint also exercises real base ntpd apply/rollback
inside a disposable clock-denied, loopback-only VNET.

This directory contains the pinned standards foundation, platform-neutral
configuration planner, and development-stage loadable target for an eventual
separately packaged `ietf-ntp@2022-07-05` provider. Native Linux/FreeBSD
production activation/readback are not enabled; installing the current source tree does not
install this target or advertise RFC 9249 support.

RFC 9249 defines a top-level `/ntp` presence container for NTPv4 and NTPv3
compatibility.  It covers unicast, broadcast, multicast, and manycast modes;
symmetric-key authentication; ACL references; interface configuration; clock
and association state; statistics; and the
`statistics-reset` RPC.  Each feature will be advertised only after its native
configuration, operational projection, rollback, and platform tests exist.

## Model provenance

The files in `models/` are unmodified IANA-published modules:

- `ietf-ntp@2022-07-05.yang`, SHA-256
  `f49f1c9a6bcb3c06950f5beecbb90a4aced98bfd6195f009382b35583a8dc16d`;
- `ietf-access-control-list@2019-03-04.yang`, SHA-256
  `d32d1c4c8a4bef34d86295d78aa9aadb888a7a0c38b56048f71fea4b1962d2f1`;
- `ietf-packet-fields@2019-03-04.yang`, SHA-256
  `312a4b58a55714411ff9a3a36088be3aeaabe720fb663a56fea70fa00b4bcd03`;
- `ietf-ethertypes@2019-03-04.yang`, SHA-256
  `952dcb78026852e77ef01a7acdc38aab2bae81f7c4142a2dbd862c640c23cc20`;
- `ietf-routing-types@2017-12-04.yang`, SHA-256
  `45b2207ec63173760e10e1dd5a9d6023ff03a0427904208fe86c0bc747df59a1`.

The complete import closure also uses the pinned `ietf-system`,
`iana-crypt-hash`, and `ietf-interfaces` sources already shipped by the system
and interface providers, plus dangd's pinned `ietf-inet-types`,
`ietf-yang-types`, and `ietf-netconf-acm` library modules.  The CMake schema
test passes those locations explicitly and loads `ietf-system` as implemented,
which checks RFC 9249's mutual-exclusion constraint against RFC 7317 NTP.

## Ownership and migration contract

RFC 9249 `/ntp` and RFC 7317 `/system/ntp` are intentionally alternative
configuration surfaces.  Both ultimately control the same daemon, native
configuration files, sockets, and clock discipline.  The existing system
provider therefore claims dangd's generic exclusive `ntp` resource domain.
The development RFC 9249 provider claims the same domain.  Loading both is a
configuration error detected by dangd's ordinary plugin contract; dangd needs
no knowledge of either module.

Migration is an explicit operator action:

1. read and archive the current `/system/ntp` configuration;
2. remove `/system/ntp`, validate, and commit while the system provider is
   still loaded;
3. stop dangd, replace the system package or load set with the RFC 9249
   provider, and run `dangd --check`;
4. translate the archived intent to `/ntp`, validate it, and commit;
5. verify `/ntp/clock-state`, associations, and statistics before declaring
   the migration complete.

There is deliberately no automatic translation: the models have different
feature sets and translating an unsupported mode or authentication choice
silently would violate dangd's fail-closed transaction policy.

## Configuration and transaction-planning boundary

`src/ntp_config.cc` parses complete datastore snapshots without reading or
changing host state. It currently projects the `/ntp` presence state, listener
port, local reference-clock stratum, non-deprecated symmetric authentication
keys, access-rule bindings, and unicast server/peer associations. YANG defaults
are explicit, identity prefixes are normalized, system-ordered lists are
canonicalized, key references are checked, and malformed or augmented content
fails with an attributed RFC 9249 path. The deprecated cleartext `keystring`
case is deliberately rejected; only the hexadecimal representation and
non-deprecated HMAC-SHA-2 or AES-CMAC identities are accepted.

The planner compares two parsed snapshots and emits deterministic English
actions plus dependency edges. It never includes key bytes in descriptions.
Service shutdown precedes destructive association removal, old associations
precede obsolete key replacement, authentication/access/port prerequisites
precede new associations, and service startup depends on every configuration
step. These are plans only: they make transaction ordering testable before a
daemon-specific adapter is allowed to act.

`dangd_ntp_plugin` wraps this layer in ABI v10 for development and contract
testing. It returns `ietf-ntp` as the implemented source and the pinned RFC
8519/RFC 8294, `ietf-interfaces`, and `ietf-system` closure as import-only
sources, claims the exclusive `ntp` resource domain, retains complete
before/proposed projections during prepare, validates the dependency graph,
and publishes every planned step through the generic hardware-action
interface. Deactivation and activation steps use the corresponding generic
action classes, and all errors retain an RFC 9249 path.

The development target advertises only `ntp-port`, `authentication`,
`hex-key-string`, and `unicast-configuration`. In particular,
`access-rules` stays disabled even though its syntax can be parsed: dangd does
not yet have an RFC 8519 ACL datastore owner, so enabling that feature would
offer a leafref target users cannot manage. Deprecated authentication and all
interface-mode features also remain disabled.

In ordinary deployments, apply, rollback, and ABI-v5 operational callbacks return an
attributed `... unavailable` error. Linux validation additionally translates
the proposed tree to complete managed chrony file images, so daemon-specific
semantic gaps fail before any hardware action can run. The operational
callback exists because the inherited ABI-v5 contract must provide it, but
it never fabricates clock state. This is a safety boundary, not a mock backend.
The target is not part of any install or package component until both supported
operating systems have acknowledged apply, readback, and rollback
implementations.

## Native adapter and daemon selection contract

The development plugin now creates one typed native adapter per prepared
transaction. The adapter receives immutable before/proposed projections and
one dependency-ordered action at a time. Each action has a retained checkpoint
for its native before-image and acknowledgement state. A production adapter
must capture reversible state before mutation, set `applied` only after the
daemon or service manager acknowledges the change, compensate only an
acknowledged checkpoint, and erase retained secrets when the transaction is
released. Operational data is returned through the same selected adapter and
must be a complete observed image rather than a projection of intended config.

Daemon selection is explicit through `DANG_NTP_DAEMON`:

- unset or `auto` chooses `chrony` on Linux and base `ntpd` on FreeBSD;
- `chrony` is accepted only on Linux;
- `ntpd` is accepted only on FreeBSD;
- every other value, including a daemon from the other platform, fails prepare
  at `/ietf-ntp:ntp` before any hardware action is available.

This is intentionally a narrow support declaration, not daemon autodetection.
It prevents an installed but unintended implementation from silently taking
ownership of the host clock. The Linux adapter now also renders a deterministic
chrony include fragment and separate key-file image. It maps listener port,
`local stratum`, 128- or 256-bit AES-CMAC keys, and
unicast server/peer associations. It normalizes colon-separated hexadecimal
keys without placing their bytes in errors. These semantics fail closed at
their model path:

- `source` on an association, because chrony's interface binding is global;
- `burst` or `iburst` on a peer, because chrony supports them only on servers;
- an association key unless authentication is enabled and the key is trusted;
- AES-CMAC material that is not exactly 128 or 256 bits;
- modeled HMAC identities, because chrony's SHA MACs use a different algorithm;
- `master-stratum` 16, because chrony's local reference supports 1 through 15;
- access rules until an RFC 8519 datastore owner and exact ACL mapping exist.

The generated key-file path is
`/etc/chrony/dangd-rfc9249.keys`; native installation will use mode 0600 and
must verify that the host configuration includes the managed fragment before
restart. Ordinary deployment does not write these files; the native tests use
disposable paths instead. Linux and FreeBSD readiness flags remain false, and
ordinary apply, rollback, and operational readback still fail closed. Native
code must prefer daemon or service-manager APIs and must never invoke a shell.

Broadcast, multicast, and manycast interface modes currently fail closed at
`/ietf-ntp:ntp/interfaces`. They require explicit cross-daemon mappings before
the parser accepts them. VRF behavior is also still pending because the base
RFC 9249 module does not contain a VRF node; any supporting augmentation must
be selected and pinned rather than inferred.

## Development and validation

Run the schema test through CTest after configuring against a dang checkout:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DDANGD_ROOT=/path/to/dang
cmake --build build --target dangd_ntp_plugin ntp_config_test \
  ntp_chrony_config_test ntp_plugin_contract_test
ctest --test-dir build -R rfc9249 --output-on-failure
```

`src/managed_file.cc` now supplies a tested per-file replacement primitive for
both POSIX platforms. It retains bytes, owner/group and permissions, atomically
renames a synchronized temporary file, synchronizes the directory, and can
restore either an existing file or absence. It refuses symlinks, hard links,
non-regular files and changes made outside its transaction. A directory-sync
failure after rename retains rollback state because the replacement is already
visible. Captured secret buffers are erased on release. This helper expects a
trusted existing parent directory and is used by the disposable native action path;
it does not provide crash recovery or atomicity across multiple files.

`src/chrony_files.cc` now coordinates the pair: it captures both before-images,
installs keys before the fragment, removes the fragment before keys, and
compensates in reverse order on failure. Failed compensation retains retryable
recovery state. The service adapter must keep chrony stopped until recovery
finishes; the helper itself cannot acknowledge service state. The pair remains
an in-memory compensating transaction, not a crash-recoverable atomic update.

`src/chrony_transaction.cc` now implements the service bracket around this pair.
The shared `TimeService` boundary requires observed state after job completion;
request acceptance alone is insufficient. Apply acknowledges stopped state,
changes files, and activates a present configuration. Compensation confirms
stopped state again (a failed activation may have started the daemon), restores
files, and restores the initial active/inactive state. Any compensation failure
retains retryable recovery state. File recovery failure keeps the daemon
stopped. Tests use real files and injected service outcomes, including errors
that change native state.

`src/linux/chrony_service.h` implements this boundary through shared
`plugins/common/systemd_unit.cc` native sd-bus calls. It subscribes before
enqueueing, correlates the exact job (including early signals), and checks
observed ActiveState afterwards. Method calls have five-second timeouts and
job completion a thirty-second limit. State readback loads/retains units that
systemd may unload after stopping. Failed starts are rejected; an acknowledged
stop may leave an inactive or failed unit, both stable non-running states.
RFC 7317 uses the same helper for its reload/restart and stop operations.

The explicit privileged `ntp_systemd_native_test` accepts only disposable unit
names defined in `tests/systemd`. Linux validation installed those definitions
under `/run/systemd/system`, tested start/reload/stop/repeated stop and failed
start, then removed the definitions and reloaded systemd. Default CTest never
runs service mutations. This is service-manager evidence, not a live chronyd
configuration/readback test. The loaded plugin now uses this boundary only in
the explicit disposable test mode described below.

`src/chrony_action_adapter.cc` now connects the planner's ordered ABI hardware
actions to staged stop/install/activate. It captures shared before-images,
installs the complete file pair once while stopped, and activates only at the
activation step. Skipped or replayed actions fail; reverse callbacks restore
the shared transaction once and clear each acknowledged checkpoint.

On Linux, `DANG_NTP_NATIVE_TEST_ROOT` must explicitly name an existing disposable
directory starting with `/tmp/dang-ntp-` (no `..`), and
`DANG_NTP_NATIVE_TEST_UNIT` must be `dangd-ntp-native-test.service` or
`dangd-ntp-native-fail-test.service`. The adapter then uses `managed.conf` and
`managed.keys` in that directory. Both variables are a development-only test
boundary, not installation options. Without this exact pair, mutation remains
closed. Readiness flags and operational publication remain unchanged.

The privileged `ntp_plugin_native_test PLUGIN UNIT` creates its temporary root,
loads ABI v10, applies each action, and verifies files/service restoration through
reverse callbacks. The failure unit proves compensation after failed activation.
Linux ran both successfully. This uses disposable systemd units, not chronyd,
and does not prove daemon configuration acceptance or clock-state fidelity.

Disposable wrappers must keep PID, drift, log and command-socket paths at the
fixed `chronyd.pid`, `chronyd.drift`, `logs` and `chronyd.sock` children of the
managed-fragment directory. Traversal, sibling directories, managed-input
collisions and repeated infrastructure directives are rejected without
echoing arguments. This lexical policy does not eliminate races with
privileged concurrent filesystem changes.

`src/chrony_preflight.cc` now checks the text ownership boundary of a dedicated
wrapper: exactly one literal managed include, known infrastructure directives,
and no unmanaged time sources, keys, listener/local-clock policy, source
directories or alternate includes. Error messages report line numbers without
echoing directive arguments. A production wrapper cannot enable unmanaged
access rules; the disposable test mode alone allows `bindaddress 127.0.0.1`
and `allow 127.0.0.1`. This intentionally rejects the distribution configuration
that merges DHCP and other external time sources with the managed tree.

Linux also supports the exact live-test pair: root `/tmp/dang-ntp-live-test`
and unit `dangd-ntp-live-test.service`. Its wrapper is checked during service
capture before any stop/file mutation. The native harness proves a competing
source fails before mutation, applies port 1123 and local stratum 8, receives a
correlated NTPv4 reply over loopback, and restores files/inactive service state
through ABI rollback. The service starts chronyd with `-x`, which disables
system-clock adjustments, and removes CAP_SYS_TIME. The test uses a private
PID file and command socket and a test-local copy of installed chronyd at
`/run/dangd-ntp-live-chronyd`; this avoids Ubuntu's executable-path AppArmor
restrictions without changing the host policy. Runtime unit/binary fixtures
are removed after testing. This validates one real daemon configuration slice,
not full NMDA state, authentication, source behavior or production installation.

`src/chrony_deployment.cc` now opens each path component without following
symbolic links and validates directory/file ownership and permission bits.
The dedicated root and configuration files belong to the daemon supervisor's
effective UID; ancestors belong to root or that UID. Group/other writable
ancestors are rejected except root-owned sticky system temporary directories;
the dedicated root cannot use that exception. Wrapper/fragment/key files must
be singly linked regular files, and keys have no group/other permissions.
The wrapper is read from its checked descriptor with a 1 MiB limit.

The live adapter additionally reads structured systemd `ExecStart` through the
shared native helper. It requires one direct trusted executable and the exact
`-n -x -u root -f WRAPPER` test argv, with no ignored startup errors, alternate
wrappers, substitutions or extra flags. The executable and its ancestors are
checked too. These checks run before initial service capture and again before
activation. Stop remains available even if later checks fail, allowing
compensation. Native tests prove unsafe directories and public keys fail before
mutation, then verify live NTP and rollback with corrected permissions.

These are preflight checks, not locks against privileged concurrent edits.
The service-policy boundary is now built and validated on Linux. Structured checks reject auxiliary command
hooks, drop-ins, environment configuration, root/working-directory overrides,
bind mounts, temporary filesystems and extended privilege-changing command
flags. The dedicated unit requires notify/no-restart, root credentials,
NoNewPrivileges and no CAP_SYS_TIME, and its definition file is checked for
trusted ownership and permissions.

The live identity check uses pidfd_open and a retained procfs directory
to compare executable device/inode, exact NUL-delimited argv and real/effective/
saved/filesystem UIDs, rejects process exit during observation, and compares
MainPID before and after. It runs after activation and when capturing an active
service. Native tests reject an unrelated process and a real auxiliary-command
drop-in before mutation, then pass live activation/NTP/rollback with the valid
service. The optional `expect-policy-refusal` argument to the native harness
exercises the disposable override in `tests/systemd/ntp-live-refused-override.conf`.
Production selection and
broader observed-state readback remain pending; this is not a complete security
audit of every systemd namespace/resource option.
### FreeBSD base-ntpd translation

`src/freebsd/ntpd_config.cc` renders deterministic server and symmetric-peer
configuration with numeric IPv4/IPv6 addresses, explicit NTPv3/v4 and polling
exponents 4–17, preference and server-only burst/iburst. This follows the
[FreeBSD ntp.conf manual](https://man.freebsd.org/cgi/man.cgi?query=ntp.conf).
The FreeBSD adapter runs these semantic checks during validation without
installing files or touching the host time service.

Custom listener/association ports, association-specific source interfaces,
authentication keys/enabled authentication, reference-clock master and RFC
8519 ACL intent are rejected with module/path attribution, not silently
discarded. ntpd's `enable/disable auth` does not mean enable/disable packet
authentication, so the translator never uses it as a substitute. Multicast,
unspecified, IPv4-mapped IPv6 and special `127.127.x.x` driver addresses are
refused, as are directive injection and polling values the daemon would clamp.
Failure clears output and diagnostics omit key material/address arguments.

The portable `rfc9249_ntpd_translation` test compiles the actual FreeBSD
adapter on any POSIX build host, exercises translation/refusals and verifies
that apply and operational publication remain closed. This is not native
FreeBSD daemon evidence. A separate native FreeBSD build/run now passes the
six translation/adapter tests and five wrapper-policy tests, as recorded in
VALIDATION.md; that translation checkpoint did not start ntpd. Later isolated
VNET tests exercise real lifecycle and transaction recovery, described below.
Production deployment selection, ABI action wiring and operational readback
remain unfinished.

### FreeBSD service-bracketed transaction

`src/freebsd/ntpd_transaction.cc` now coordinates one managed configuration
file using the shared `src/time_service.h` observed-state contract. Chrony
uses the same contract; no daemon-specific interface was added to dangd.
The caller supplies an already validated translator image and trusted file
path. Capture records bytes/metadata and initial service activity without
mutation. Apply acknowledges stop, replaces the file, then acknowledges
activation. Removing `/ntp` removes the file while leaving the service stopped.
Stop/install/activate are also available as staged operations for future ABI
dependency-order integration; skipped or replayed stages are refused.

Failure is not assumed to leave a daemon unchanged. Compensation confirms
stopped state, restores original bytes/metadata, and restores initial activity.
Outside file edits and restoration failures block restart; failed recovery
retains an in-memory checkpoint for retry. Destruction does not mutate files
or services. Durable worker/host crash recovery is not implemented here, and
authentication will need ordered multi-file compensation before activation.

Twelve transaction tests pass locally and natively on both Linux and FreeBSD,
using real disposable files and injected services. They cover ordering,
partial native outcomes, metadata, absent files, removal, outside edits,
post-rename durability failure and recovery retries. Eight chrony transaction
tests also pass on both platforms after the shared contract extraction.
These do not run ntpd, and the FreeBSD adapter still refuses actual apply.
Native service acknowledgement, deployment/process ownership checks, ABI
action wiring and live daemon tests remain required.

### Native pinned-process exit boundary

`plugins/common/process_descriptor.cc` provides shared Linux pidfd and
FreeBSD procdesc observation, explicit signaling and bounded stop/exit
acknowledgement. It uses native syscalls rather than spawning a service CLI or
signaling a numeric PID. See the
[FreeBSD process-descriptor manual](https://man.freebsd.org/cgi/man.cgi?query=pdfork&sektion=2)
and [Linux pidfd_send_signal documentation](https://man7.org/linux/man-pages/man2/pidfd_send_signal.2.html).
Callers retain and serialize descriptor lifetime; this helper never closes,
reaps or spawns a process. The caller must separately verify daemon identity,
configuration and readiness before treating a live process as an active service.

Stop validates the deadline, sends SIGTERM to that descriptor and observes
exit. Deadline expiry is failure with the descriptor retained, not evidence
that the process stopped. No automatic SIGKILL escalation occurs; force kill
is an explicit separate operation. Invalid/ordinary descriptors and unknown
events fail closed. Linux `/proc/PID` directory descriptors are also refused
before signaling: Linux accepts them for signals, but their readability does
not mean process exit. The test harness uses disposable children, including one
that ignores SIGTERM and remains alive after a 50-ms stop timeout; explicit
force cleanup affects only the fixture's own child.

Five native child-process tests plus three policy tests pass on Linux and
FreeBSD; the local unsupported-platform policy tests also pass. No ntpd was
launched and this helper is not yet wired to the FreeBSD adapter. Dedicated
launch/readiness, trusted process selection and transaction/ABI integration
remain necessary before actual apply can be enabled.

### Pinned executable startup

`plugins/common/process_launch.cc` adds shared direct startup from an open,
caller-validated ELF executable descriptor. Linux uses atomic
[`clone3(CLONE_PIDFD)`](https://man7.org/linux/man-pages/man2/clone.2.html)
and FreeBSD uses `pdfork`, so startup does not rely on dangd's SIGCHLD or
child-reaping policy. No numeric-PID signaling or service CLI is involved.
Fixed arguments are bounded and NUL-free; scripts and set-ID files are
refused. The caller still supplies the executable allowlist, owner/path/argv
validation, privilege/namespace policy and application readiness checks.

The child receives an empty environment, `/` as cwd and `/dev/null` on
standard streams. Inherited application descriptors are closed, lifecycle
signals are reset and the mask is cleared. Parent thread signal masks are
restored after child creation. Child setup performs no allocation or C++
destruction before descriptor-based exec; an errno-only handshake reports
failure without arguments. Execution acknowledgement uses a bounded wait;
preparatory file/fork syscalls may still incur kernel I/O delay. See
[FreeBSD fexecve](https://man.freebsd.org/execve%282%29) and
[Linux fexecve](https://man7.org/linux/man-pages/man3/fexecve.3.html).

Success means execution and observed process existence, not accepted NTP
configuration or readiness. A created child reference is retained even on
failure for explicit stop/close/reap; timeout never automatically kills or
relaunches it. This is not a privilege sandbox, daemon adoption or recovery
after a supervisor crash. Linux requires clone3, execveat and close_range;
unsupported/filtered kernels fail closed, without a PID-based fallback.

Seven native tests and three policy tests pass on each of Linux and FreeBSD,
using only a harmless fixture executable. The tests cover execution/stop,
environment/fd/signal isolation, ignored SIGCHLD, an allocating parent thread,
secret-free exec failure, malformed arguments and script/set-ID refusal.
No ntpd or host clock was touched. Daemon-specific deployment validation,
readiness and TimeService/transaction/ABI integration remain before actual apply.
Both adapters then need NMDA operational readback and isolated tests.
Programmatic daemon or service-manager APIs are required where the platform
supplies them; a process boundary is acceptable only when no supported API
exists and must use an absolute executable path and fixed argument vector
without a shell.

### Local NTP endpoint readiness

`ProbeLocalNtp` uses a direct connected UDP socket, accepting only literal
`127.0.0.1` or `::1` and an explicit nonzero port. One query has a fixed
1..30000ms deadline; interruptions never extend it and there is no retry or
clock adjustment. The supported [RFC 5905](https://www.rfc-editor.org/rfc/rfc5905)
subset is a 48-byte NTPv4 server response with a matching origin timestamp,
nonzero receive/transmit timestamps and stratum 1..16. A narrow startup exception
accepts LI=3/stratum=0/refid=INIT as responding but unsynchronized; FreeBSD base
ntpd uses this encoding before acquiring a source. The request carries a
current-era transmit timestamp with an unpredictable fraction. Wrong version,
mode, origin, length, rejection kiss-of-death or invalid timestamps fail closed;
RATE/DENY/RSTR and unknown stratum-zero responses remain refused. MACs and
extensions are deliberately unsupported by this unauthenticated local probe.

Successful readiness means only that the selected endpoint responded. LI=3 or
stratum=16 produces `synchronized=false`, not activation failure by itself.
Even `synchronized=true` is a daemon assertion, not measured clock accuracy.
Pair readiness with pinned process/deployment ownership and configuration
checks; a UDP response cannot establish which process owns the socket or which
configuration it loaded. Production service/transaction wiring remains closed.
Five fake-responder tests pass locally and natively on Linux and FreeBSD,
covering IPv4/IPv6, synchronization distinction, nine malformed-response cases,
silence and input refusal. The original fake-responder checkpoint used no real
time daemon; the later live VNET checkpoint below validates the INIT exception.

### Readiness-aware transaction acknowledgement

`ReadyTimeService` wraps an independently trusted `TimeService` lifecycle.
Use it as the service supplied to `NtpdTransaction`: starting now requires
observed activity, a successful local probe, and a final activity observation.
Unsynchronized but responding is acceptable. Stop requires observed inactivity
and never depends on UDP. `Active` reports lifecycle activity only so capture
can preserve the original state even when the old daemon is unready.

A failed probe does not implicitly stop or relaunch anything. It reports
failure to the transaction, which acknowledges stop, restores the original
file and restarts only if originally active. If readiness fails during that
restoration, the recovery checkpoint remains pending for explicit retry.
Eight injected-lifecycle/probe tests include real scratch-file restoration,
failed restoration retries, and an exit during the probe. They do not validate
a real ntpd lifecycle. This wrapper must not be used with a guessed endpoint:
exclusive endpoint ownership and trusted native process/service selection are
still required. Production adapter/ABI wiring, durable crash recovery and
operational readback remain gated; dangd acquires no NTP-specific awareness.

### Owned foreground process lifecycle

`ProcessTimeService` implements lifecycle activity using the exact child
created by the pinned executable launcher. Supply a separately trusted,
borrowed executable descriptor, fixed foreground arguments and an initially
empty caller-owned child record. Existing host daemons and populated records
are not adopted. The record and executable must outlive the service; serialize
all calls, external reaping and descriptor access.

Compose this lifecycle with `ReadyTimeService`, then pass that decorator to
`NtpdTransaction`. Process start alone acknowledges exec/existence, not NTP
readiness. Failed exec and unexpected exit block another launch until explicit
stop recovery. Repeated successful start of a live child is idempotent. Stop
requests SIGTERM, observes exit, then uses shared `ReleaseExitedProcess` to
reap through Linux `waitid(P_PIDFD)` or FreeBSD 15.1+ `pdwait` and close the
record. Unsupported release APIs fail closed. Stop timeout retains the child
authority, without forced kill or duplicate launch. Another reaper/ignored
SIGCHLD is acceptable only after exit has been observed. Reap errors retain
the record; a close attempt clears it even on error to avoid retrying a reused
descriptor number. Destruction never mutates the host: owners must explicitly
stop/release children, including failed-launch references.

Seven native tests pass on Linux and FreeBSD using a harmless fixture, including
an ignored-termination timeout, explicit recovery, ignored SIGCHLD, rejected
adoption, failed exec and non-mutating destruction. No real time daemon is
launched. Daemon-specific foreground invocation, deployment/endpoint ownership,
privilege confinement, syntax acceptance and live transaction/ABI wiring remain
before production activation; this cannot supervise a double-forking daemon or
recover children after a supervisor crash.

### FreeBSD deployment preflight

`PrepareNtpdDeployment` retains a checked executable descriptor and dedicated
directory descriptor, using the common `OpenTrustedDirectory` and
`OpenTrustedExecutable` helpers. Every component is opened without following
symlinks. Ownership, regular-file type, link count and write/special-mode bits
are checked. Production selects `/usr/sbin/ntpd`, owner 0, and disallows temporary
ancestors; scratch tests explicitly permit sticky system temporary ancestors,
never a writable dedicated leaf. Embedded NUL and non-normalized paths fail
before native pathname truncation. Existing managed configuration, PID and drift
files receive equivalent file checks; they may be absent before installation.

The returned argv is exactly the binary followed by `-n -c <root>/managed.conf
-p <root>/ntpd.pid -f <root>/ntpd.drift`. No caller flags or wrapper commands are
accepted. Use the retained image descriptor with ProcessTimeService instead of
reopening its pathname; keep the deployment alive while its descriptors are
borrowed. This validates filesystem trust, not ELF format or daemon identity;
alternate binaries/owners are explicit development inputs, not production
allowlisting. The launcher still validates executable format.

Configuration contents must pass the model translator before installation.
This preflight does not parse include directives or lock against changes by a
trusted owner. Nor does it establish endpoint ownership, clock confinement,
syntax acceptance, or crash recovery. FreeBSD base ntpd 4.2.8p18 documents `-n`
as foreground and `-x` as slew, not a no-clock-change mode. Therefore no actual
ntpd is launched at this checkpoint; live validation needs explicit confinement.
The existing chrony path checks also now reject embedded NULs rather than
validating a native truncated pathname. See VALIDATION.md for platform evidence.

The final ntpd and chrony deployment suites now pass seven tests each on Linux
and FreeBSD. FreeBSD also builds `ntp_ntpd_deployment_native_test`, an explicit
privileged file-preflight executable, excluded from normal CTest. To repeat:
create a root-owned directory with `sudo mktemp -d /tmp/dang-ntpd-native-XXXXXX`,
then pass its returned absolute path to `sudo <build>/ntp_ntpd_deployment_native_test
<directory>`. It checks the real `/usr/sbin/ntpd` image and fixed argv but
does not execute it, install configuration or create PID/drift files. Temporary
ancestor permission here is an explicit test-only exception. Retain the empty
scratch directory for inspection, or remove that exact directory afterwards.
Passing this check is not live activation, clock confinement or production
readiness evidence.

### Clock-denied FreeBSD launch boundary

The shared `LaunchProcessDescriptor` and `ProcessTimeService` accept an optional
`freebsd_clock_jail` ID. Nonzero selects a caller-owned persistent jail; zero
keeps the existing unconfined default. Before fork the launcher gets a retained
jail descriptor and verifies `allow.adjtime=0` and `allow.settime=0`. The child
attaches through that descriptor, checks the same object's permissions again,
then closes the descriptor before exec. There is no arbitrary post-fork callback,
shell or dangling numeric-ID lookup. Linux/macOS refuse this option, and FreeBSD
kernels without descriptor-based jail APIs fail closed.

The [FreeBSD jail manual](https://man.freebsd.org/cgi/man.cgi?query=jail&sektion=8)
and [kernel privilege checks](https://github.com/freebsd/freebsd-src/blob/main/sys/kern/kern_jail.c)
define the two clock grants. The owner must keep both disabled throughout child
lifetime; external privileged administrators can still change jail policy.
This is a clock-privilege boundary, not a complete privilege/filesystem/network
sandbox, a way to discipline the production host clock, or automatic jail
creation/adoption by dangd. A live NTP test also needs an exclusively owned
endpoint and explicit configuration/lifecycle wiring.

FreeBSD's explicit root-only `process_clock_jail_native_test` creates its own
temporary persistent jail through native APIs, with IP4/IP6 disabled and host
filesystem root. It launches only the harmless `process_launch_fixture`; the
fixture attests jailed state, while the launcher performs the permission checks.
It then tests each forbidden clock grant with no child running, stops/reaps
the fixture and removes the jail. Build that target and run `sudo
<build>/process_clock_jail_native_test <absolute-build-path>/process_launch_fixture`.
No clock-setting syscall is used. This shared-root test must never be described
as filesystem confinement or live ntpd readiness evidence; production remains
disabled pending isolated endpoint and actual daemon transaction tests.

### Live base ntpd in an isolated VNET

FreeBSD's explicit root-only `ntp_ntpd_vnet_native_test` composes the retained
deployment, clock-denied ProcessTimeService, ReadyTimeService and NtpdTransaction
against actual `/usr/sbin/ntpd` 4.2.8p18-a. Build that target, then run `sudo
<absolute-build-path>/ntp_ntpd_vnet_native_test`. It is excluded from normal
CTest and production installation; all jail/interface control uses native APIs.

The harness creates its own VNET jail, verifies a private stack and configures
only its lo0 using ioctls. No NIC, LAN attachment or default route is supplied.
It launches bounded probe helpers in the same jail, preventing a host daemon
from satisfying readiness. ntpd's test-only policy listens only on 127.0.0.1
and keeps both clock grants denied. The filesystem root is shared solely for
base executables/libraries; config/PID/drift and helper files are contained in
one root-owned private scratch directory. ntpd may write ordinary guest syslog
messages; its attempted clock adjustments are logged as permission-denied.
This is not a full filesystem sandbox or a production deployment recipe.

The test applies a translator-validated loopback server association, restarts
the exact process, rolls back bytes/0640 mode/root ownership and rechecks the
actual endpoint. It also injects post-start readiness failure, tests failed
recovery readiness followed by explicit retry, and tests config removal while
stopped followed by restoration. It stops/reaps owned daemon/helpers, removes
the jail and cleans its exact scratch tree. The observed startup reply is
LI=3, wire stratum=0, INIT: responsiveness only, never synchronization or
clock accuracy. The acceptance is backed by [base ntpd's transmit/startup code](https://github.com/freebsd/freebsd-src/blob/main/contrib/ntp/ntpd/ntp_proto.c),
and all packet length/version/mode/origin/timestamp checks still apply.

Five expanded readiness tests pass on Linux and FreeBSD, including seventeen
malformed/rejection variants and the tight INIT exception. All 52 local groups
pass. Live kernel/endpoint evidence here is FreeBSD IPv4-only; Linux production
activation, IPv6 live tests, daemon semantic/NMDA readback, authentication,
broader model coverage, durable recovery and production ABI wiring remain open.

### Ordered ntpd plugin-action bridge

`CreateNtpdActionAdapter` now supplies the existing `NativeAdapter` contract
over an explicitly supplied TimeService and trusted managed path. It freezes
the complete action plan and rendered before/proposed images, captures once,
acknowledges stop before the file stage, installs the complete proposed image
once, and starts only at the terminal enable/restart action. Each stable
caller-owned checkpoint address is bound to its action; skipped/replayed stages,
changed images and copied/foreign checkpoints are refused. Reverse undo uses
one shared file/lifecycle compensation and is idempotent per bound checkpoint.
Failed capture has a recognized no-mutation undo; failed recovery remains
retryable. The optional fixed native prefix is trusted deployment policy for
isolated tests, not model XML or translator-validated directives. Embedded NUL
paths/prefixes and missing lifecycle are refused at construction.

The planner now adds an explicit dependency on the immediately preceding action
as well as its semantic prerequisites. Both adapters share a single file/service
transaction, so this total order must be carried by the existing generic plugin
dependency graph, not inferred from enumeration order or hardcoded in dangd.

The existing chrony action adapter now also freezes rendered images/plan and
binds checkpoint addresses, preventing a changed candidate image or copied
checkpoint from reusing captured native authority. Retained key-image buffers
and temporary comparison key buffers are wiped on release.

Five new ntpd action tests plus the existing adapter regressions cover ordering,
image binding, checkpoint identity, reverse/idempotent rollback, failed capture,
partial recovery and removal. The FreeBSD VNET harness additionally drives
actual ntpd through this bridge, rejects a copied checkpoint, reverses all
actions and verifies that releasing the adapter leaves the explicitly owned
deployment active until its owner shuts it down.

This is NativeAdapter action-contract evidence, not a loaded ABI/NETCONF or
production-factory test. The ordinary FreeBSD factory remains closed: the
module creates a new adapter per prepared transaction, while daemon authority
must persist across transactions and operational callbacks. A registered,
trusted deployment lifetime and native semantic/NMDA queries are still required.
OperationalXml fails closed rather than returning a configuration mirror; no
dangd-specific NTP/jail awareness or new host plugin-contract hook was added.

### Deployment-owned prepared leases

`NtpdDeploymentContext` is a plugin-local lifetime foundation that owns a
supplied `TimeService` across transactions. `Prepare` freezes both model
snapshots, owns stable internal checkpoints and issues exactly one exclusive
`NtpdPreparedLease`. Calls are serialized by a deployment mutex. Its immutable
action list stays readable after release; `ApplyNext` acknowledges one canonical
action at a time. `Complete` is allowed only after every action succeeds, and
must be called only after the caller's real commit decision (including its
datastore persistence). It releases the lease without stopping the daemon.
`Rollback` compensates in reverse order and releases only after success.
Once rollback is attempted, forward completion is forbidden, even when every
forward action previously succeeded; failed compensation cannot discard its
before-image through `Complete`.

Dropping an unused lease has no recovery obligation. Dropping an attempted
lease retains its adapter, before-image and checkpoints in the deployment;
destruction never performs native compensation. Until explicit `Recover`
succeeds, new preparations, activity observations and shutdown are refused.
Failed recovery retains the same checkpoint for retry. Failed Capture also
has a recognized no-mutation undo. `Shutdown` is an explicit observed stop,
not automatic force escalation. ObserveActive is lifecycle activity only;
it is not an RFC 9249 semantic/NMDA state query.

The caller must also retain the underlying executable/process/jail/probe
authority borrowed by its service, keep the context until recovery/shutdown
are resolved, and exclusively own its endpoint. This does not implement daemon
adoption, module-unload safety or durable crash recovery. Production module
registration/bootstrap and native operational queries remain open; the normal
factory is still closed. No per-plugin dangd logic or new host hook is needed.

Five controller tests cover conflicting/early completion, unused/no-op release,
abandoned file mutation, failed/retried recovery, failed capture, partial rollback
and invalid deployment policy. Together with five action tests they pass on
Linux and FreeBSD. Linux uses injected lifecycles, not a production time daemon.
The explicit FreeBSD VNET suite also accepts a real changed configuration,
releases the completed lease with ntpd still active, abandons a later attempted
change, verifies exclusivity and restores the accepted bytes/activity through
explicit recovery. Observed shutdown and owned process/jail cleanup pass.

### Native dependency ownership and host outcome boundary

The context constructor accepts an optional `std::shared_ptr<void>`
`dependency_owner`. Put all storage borrowed by the supplied service (pinned
executable, process record, jail authority and readiness callback dependencies)
in a single caller-defined bundle and pass its strong owner here. The context
and any retained lease keep that bundle alive; the lifecycle object is destroyed
before the bundle. The bundle must not hold a strong reference back to the
context or lease: that would create a cycle. Without an anchor, the earlier
explicit borrowed-lifetime requirement still applies. Storage lifetime does
not prove endpoint exclusivity, file trust, readiness identity or safe unload.
Shutdown/recovery must still finish before native ownership is finally released.

The FreeBSD live test now bundles its deployment descriptors, process/jail
records, lifecycle and probe resources. After handing this bundle to the
context, the setup caller drops its own strong reference; real apply/complete,
release/recovery and observed shutdown still use the retained authority. This
is test-only resource composition, not an automatically registered deployment.

Registration also requires a **generic** host outcome boundary. Current ABI v1–9
`release` has no outcome argument: it runs after successful native application
as well as aborted/rejected work. The host now retains successful plans and
preparations through persistence, accepting them via generic runtime
`CommitPrepared` after the existing backend decision notification. Abort
compensates retained actions before release. This fixes the earlier premature
release. ABI v10 now supplies accepted/aborted/recovery-required acknowledgements
and copied worker dispatch, retaining failed acknowledgements for immutable live
retry. NTP now exports ABI v10 and adopts that bookkeeping boundary, but has
not registered its persistent deployment/recovery context. Therefore
neither `release`, all-applied checkpoints nor reconciliation success may be
treated as authorization to call `NtpdPreparedLease::Complete`. Adoption must
map explicit acceptance to Complete, completed compensation to release, and
unresolved work to context-owned recovery. Durable obligation/restart recovery,
administrative retry, safe unload and native operational readback remain open.
No NTP-specific host hook or hidden signal is introduced; production
registration remains disabled.

### NTP outcome acknowledgement guards

The deployment lease now provides explicit `RetainRecovery` bookkeeping for a
future registered recovery-required callback. It hands the exclusive claim back
to the context while retaining the entire attempted record and native dependency
anchor. It does not compensate, read activity, probe, or touch files. Repeats are
idempotent even after recovery/new preparation; unused, accepted or compensated
leases cannot be reclassified. Explicit `Recover` owns all native undo. Keep the
deployment owner alive after releasing the lease. This primitive is tested with
failed capture/undo and real FreeBSD clock-denied VNET ntpd, but is not yet wired
into an ordinary platform deployment. The module's outcome callback now routes
through a plugin-local adapter finalization hook, and an explicitly supplied
context adapter implements that hook. The module still constructs ordinary
adapters without a persistent owner. This does not supply durable recovery or
module-unload safety.

### Loaded owner registration validation

The module now has a module-lifetime context separate from prepared handles.
Prepare selects the context-backed adapter only when that context already owns
a deployment; ordinary bootstrap supplies none and retains its closed platform
selection. A separately built `ntp_plugin_owner_fixture` uses the same plugin
source/table/callbacks with test-only bootstrap. Its fake lifecycle and temporary
file are injected internally before the standard v10 initializer exposes the
table. Failed bootstrap returns no table, never silently falls back. Fixture
controls and `DANG_NTP_OWNER_FIXTURE_FILE` exist only in this non-installed test
module, not the ordinary module or dangd contract.

`ntp_plugin_owner_test` loads the fixture and uses standard prepare, validate,
hardware action, outcome and release callbacks. It proves exclusive preparation,
accepted release with unchanged file/service-call count, failed reverse undo,
immutable/idempotent recovery acknowledgement, recovery retention after opaque
handle release, blocked new work/shutdown and explicit retry restoring accepted
bytes. Shutdown completes before unloading. The ordinary module contract checks
that fixture controls are absent. Both cases pass on Linux and FreeBSD; the
Linux test deliberately exercises injected base-ntpd behavior, not systemd or
chrony. This is loaded-ABI registration evidence with an injected lifecycle, not
a live loaded daemon, safe unload with unresolved work, production trust or NMDA
readback. Trusted native bootstrap and recovery/unload policy remain required.

### Live loaded FreeBSD owner validation

On FreeBSD, the root-only `ntp_ntpd_vnet_native_test` accepts an optional absolute
path to `ntp_plugin_owner_fixture.so`. The harness pins `/usr/sbin/ntpd` through
deployment preflight and retains the fixed foreground argument vector, process
descriptor, clock-denied private VNET jail and bounded loopback readiness probe.
Only lo0 is configured, with no LAN interfaces or upstream sources. A fixture-
only retained C callback cookie bridges that validated service into the module;
no C++ ownership object crosses the dynamic library boundary. Incomplete,
duplicate and post-initialization owner registrations are refused. The ordinary
module exports none of these bootstrap/diagnostic controls.

The setup owner is dropped after registration. Standard loaded v10 callbacks
perform real native actions and accept the first configuration. On the reverse
proposal a fixture-injected stop refusal prevents compensation; recovery-required
retains the record through opaque preparation release, blocks new work/shutdown,
and allows explicit retry to accepted bytes after the refusal is removed.
Counters cover native activity and transition calls: outcome/release add neither,
and do not alter file bytes. The module retains native storage throughout.
Finally, observed shutdown stops/reaps the owned daemon, and the harness removes
the private jail. The original direct-controller mode remains independently
tested. This is live loaded-ABI evidence under explicit test bootstrap, not
ordinary production deployment/adoption, unresolved-work safe unload, durable
recovery or semantic/NMDA publication. Startup INIT responsiveness is not time
synchronization; ntpd clock operations remain denied by the jail.

### Reusable native owner bootstrap

`CreateOwnedNtpdContext(NtpdOwnedPolicy, error)` assembles the native resource
bundle instead of requiring callers to construct borrowed lifecycle pieces.
It pins root-owned `/usr/sbin/ntpd` and the dedicated directory, stores an empty
foreground child record at a stable address, constructs process/readiness
services and anchors the caller's confinement/probe resource owner. It validates
positive clock-denied jail authority through the shared read-only
`ValidateClockDeniedJail` preflight; launch repeats the retained-descriptor policy
check before fork and inside the child. Missing lifetime/probe, invalid timeout,
unconfined/unsupported platform, unsafe path or clock grant is refused.

Construction never launches, probes, writes configuration or changes jail policy.
Actions on the returned context do the existing explicit native work. Caller
must supply an exclusive loopback endpoint inside the jail and a probe running
in that same namespace. The native prefix is trusted deployment policy, not XML;
the temporary-ancestor exception is solely for explicit disposable testing.
The factory neither creates a jail nor adopts an existing daemon, certifies
configuration contents, or eliminates external-root policy/path changes. Keep
the context until recovery and observed shutdown complete; destruction is not
shutdown, force escalation or durable recovery.

The real FreeBSD VNET test transfers exclusive use only after stopping the prior
owned daemon. Negative bootstrap policies are refused, construction leaves bytes
and activity unchanged and does not consume its injected readiness probe, then
acceptance/release and recovery/retry succeed after the previous context owner
is dropped. Explicit shutdown reaps the new child before jail cleanup. This
proves the reusable constructor independently of the earlier loaded-owner test;
ordinary module bootstrap still supplies no owner. Linux chrony owner assembly,
production policy/endpoint integration, durable/admin recovery, unload safety
and semantic operational publication remain separate work.

### Module-created native bundle validation

The live harness also accepts `MODULE --owned-bootstrap`. It first stops the
previous harness-owned daemon, then registers a fixture-only policy containing
the trusted directory, denied-clock jail and retained confinement/probe cookie.
The standard initializer calls `CreateOwnedNtpdContext` inside the module. It
constructs its own pinned executable, child record, process/readiness services
and context, instead of borrowing the harness lifecycle. Only the jail/probe
storage is retained across the private C fixture boundary. This is not a dangd
contract extension or an ordinary-module environment activation switch.

Initialization leaves the existing file untouched and the new child inactive,
with no readiness calls. After the setup owner is dropped, standard loaded
callbacks apply and accept configuration. The reverse proposal injects readiness
failure during native compensation: the daemon may already have been restarted
and file restored, but the failed acknowledgement retains full process/file
recovery authority. Recovery-required release and retry remain explicit; pending
work blocks preparation/shutdown. Removing refusal restores accepted file bytes
and observed active state, then explicit shutdown stops/reaps the module's child.
The harness removes its private jail. The probe counter remains unchanged during
outcome/release; unlike borrowed-service mode it is not a lifecycle-call counter.

Incomplete, duplicate, mixed-mode and late registrations are refused. A separate
invalid-native-policy test confirms initializer failure, balanced cookie lifetime
and zero probe calls even when a valid fake-mode path exists: native bootstrap
failure never falls back. All 57 local groups and Linux/FreeBSD fixture/ordinary
contracts pass; both live FreeBSD owner modes pass. Ordinary production policy,
Linux chrony owner integration, durable/admin recovery, unresolved unload and
semantic operational data remain unfinished.

### Production clock authority versus test isolation

Production is intended to own the host NTP service and clock discipline, replacing
the RFC 7317 NTP surface. Clock-denied jails are test isolation, not a production
substitute for host synchronization. `NtpdOwnedPolicy::clock_policy` separates
these roles explicitly and defaults to `kClockDeniedJail`. Denied mode requires
positive denied-clock jail authority and refuses host admission. No absence of
a jail silently enables host clock access.

`kHostClockDiscipline` requires unjailed root, jail ID zero, no temporary-ancestor
exception, no test native prefix, and a mandatory read-only `admit_host_clock`
callback. The retained authority owner must anchor exclusive service/endpoint/
clock admission and probe resources. Admission must account for OS NTP daemons
and other time agents beyond dangd's generic exclusive `ntp` resource domain.
It cannot automatically stop/adopt another daemon or set time. Explicit operator
migration and production ownership checks remain separate integration work.
Pure policy validation never calls admission or probes; construction calls the
admission gate and refuses failure before creating process authority. Native
FreeBSD construction only is implemented here; Linux chrony integration remains
unfinished. No ordinary module bootstrap enables host mode yet.

Rollback restores configuration and service activity, not elapsed time or clock
corrections already made by ntpd. The plugin never attempts a compensating
backward clock step. This boundary must be reflected in operational expectations,
not represented as transactional rollback of wall-clock history.

Three policy tests pass on Linux/FreeBSD, including explicit roles, rejected test
overrides/missing authority, bounded timeouts and unknown enum refusal. The real
FreeBSD harness enters host construction only with an admission callback that
deliberately refuses: it is called once, construction returns no owner and file
bytes remain unchanged. All live actions remain in the clock-denied VNET. All
58 local groups and native loaded-owner regressions pass. Host admission success
and live host clock discipline are intentionally not exercised on the lab hosts.
Production listener/control ACL defaults also need explicit implementation before
ordinary activation: clock-authority admission is not network-access policy.

### Native competing-clock-agent veto

After successful explicit host admission, FreeBSD construction invokes the
shared `CheckHostClockAgents` snapshot veto. Unjailed root reads bounded
`KERN_PROC_PROC` records using native sysctl APIs, with a 16 MiB ceiling,
three growth retries, ABI/name/identity checks and no partial output on error.
The process-query pattern is based on the [FreeBSD native implementation](https://github.com/freebsd/freebsd-src/blob/main/lib/libkvm/kvm_proc.c).
Recognized names cover ntpd/chronyd/openntpd/ntimed, timesyncd, PTP tools,
one-shot clock tools and common VM time agents. A host candidate blocks with
name/PID/jail attribution. A jailed candidate is excluded only if the shared
native verifier confirms both clock privileges denied; failed/missing jail
inspection conservatively blocks. No PID is signaled and no service is stopped.

This veto does not prove exclusive clock ownership: custom/renamed setters,
scheduled future starts and arbitrary privileged clock operations remain outside
the bounded name catalog. Optional clock features in a recognized guest agent
can cause conservative refusal even if its time feature is disabled. Operator
admission and retained service-restart/endpoint exclusion still need independent
evidence. The check is at construction, not a continuous fence. Linux native
process discovery is not implemented by this helper and fails closed; its pure
policy evaluator is tested on Linux and FreeBSD. Ordinary activation stays closed.

Four focused tests pass per native platform; all 59 local groups pass. Real
FreeBSD ntpd is located by its owned PID/jail in the snapshot and excluded only
with actual denied-clock verification; direct and module-created VNET regression
tests pass with observed cleanup. Normal host agents are neither stopped nor
assumed absent, and host clock discipline is not granted during validation.

### Retained cooperative host-authority lease

`AcquireResourceLease` uses an existing private empty regular file, trusted
directory descriptors and nonblocking native `flock`, with close-on-exec handles.
It creates/writes/unlinks nothing. Symlinks, multiple links, nonempty contents,
special bits and group/other permissions are refused. Verification reopens the
trusted directory and checks directory/file inode identity and private policy
without releasing the lock. Replacement or policy loss fails closed; it never
repairs the file or silently reacquires another inode. Strong owners retain the
lease across preparation release and unresolved recovery.

FreeBSD host-clock construction now requires a pre-provisioned empty root-owned
mode-0600 `/var/run/dangd/host-clock.lock`, in a root-owned trusted directory,
after explicit admission and native known-agent veto. Provisioning on boot is
not implemented by this constructor and no such file is created on lab hosts.
The held lease lives in the native resource bundle. Host activation verifies
lease identity; stopping the exact owned child remains possible after validation
failure. Resolving recovery or stopping the service alone does not release the
lease: final deployment ownership must end after observed shutdown.

This is cooperative exclusion only. Nonparticipating OS agents are not fenced,
and actors must use the same local filesystem/path/namespace. Privileged inode
replacement can permit a different lease; the old owner detects it before a
later activation, not continuously. A worker crash releases descriptor locks
while a foreground daemon may survive: available lease is not proof of clean
daemon state or restart recovery. OS-service restart fencing, endpoint reservation,
safe listener/control policy, crash recovery and ordinary activation stay open.

Four lease tests and fifteen action/controller cases pass on each Linux/FreeBSD
host. They prove duplicate refusal, retained ownership after temporary/abandoned
preparation release, permission/identity failure and final release/reacquisition.
The recovery case uses real files and an injected lifecycle, not host clock
discipline. All 60 local groups pass; canonicalizing macOS disposable paths fixes
the test `/tmp` alias without weakening trusted-path rules. Existing isolated
loaded-native FreeBSD lifecycle/recovery still passes. Successful host admission
and its activation guard are not exercised live on these lab hosts.

`CreateNtpdContextAdapter` takes a shared deployment context and frozen before/
proposed configurations. It acquires one exclusive lease, checks native snapshot
and action order, and copies internal checkpoint acknowledgements into stable
host-facing mirrors. It never transfers recovery authority into those mirrors.
Reverse action rollback compensates the shared native transaction once, then
clears mirror acknowledgements in reverse order. A failed rollback keeps the
whole native record. After identity/validation checks, explicit acceptance calls
lease completion; recovery-required calls the nonmutating handoff. An unresolved
abort remains refused. Unused/completed compensation releases bookkeeping only.
Keep the supplied context alive until explicit recovery/shutdown succeeds.
The factory is dependency injection for trusted deployment construction/tests,
not an environment-variable switch or a new host ABI feature.

`PreparedOutcomeState` freezes the first valid host outcome without performing
native I/O. Acceptance requires successful provider validation, every planned
checkpoint acknowledged with its exact action identity, and no compensation
attempt. An unused aborted preparation requires no validation. Aborted or
recovery-required acknowledgement refuses unresolved checkpoints for ordinary
adapters. An explicitly supplied context adapter can acknowledge recovery only
after retaining its full record. Without that owner, the host must retain the
prepared object rather than silently discard native work.
After explicit compensation clears its checkpoints, the same abort/recovery
notification can be acknowledged. Outcomes cannot change on retry; forward
actions close once an outcome is requested or compensation begins, and accepted
decisions cannot be rolled back. Acknowledgement itself does not stop a daemon,
change a file, compensate hardware or claim disk durability.

The v8 notification drain is empty because the pinned NTP model defines no
notifications. The v9 peer-candidate count is zero: NTP associations are not
dangd distributed NETCONF transactions. Out-of-range peer/verification requests
are refused rather than inventing topology or transport policy. No new model
feature is enabled, no native readiness claim is added, and operational XML
still fails closed. The development target exports only its v10 initializer;
update development clients that previously loaded v7 directly.

All 54 local test groups pass. Loaded-module discovery and contract tests pass
on Linux and FreeBSD, as do nine outcome tests using actual managed-file
transactions with injected service lifecycle. Those unit tests explicitly link
the FreeBSD action adapter on both platforms; they do not test a live Linux
service or actual daemon synchronization. The native Linux systemd harness was
updated and compiled, but not rerun live at this checkpoint. FreeBSD's valid
loaded test uses port 123 and separately verifies unsupported port 1123 is
attributed to `/ietf-ntp:ntp/port`; this fixes test portability, not the missing
base-ntpd port implementation. Persistent owner registration, durable recovery,
administrative retry, safe unload and real operational readback remain open.
