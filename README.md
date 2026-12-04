<!-- Copyright 2026 David Cornejo -->
<!-- SPDX-License-Identifier: Apache-2.0 -->

# dang_plugins

[![CI](https://github.com/dcornejo/dangd_plugins/actions/workflows/ci.yml/badge.svg)](https://github.com/dcornejo/dangd_plugins/actions/workflows/ci.yml)

`dang_plugins` is the development home for YANG models and their implementation
plugins for the `dangd` NETCONF server. It is intentionally separate from the
server repository so model-specific experiments, platform integrations, and
release schedules do not become part of the trusted server core.

The plugin ABI and runtime contract remain owned by `dang`. This repository
includes `dangd/plugin_api.h` from an installed `dang` development package or a
specified `dang` source tree; it does not carry a private copy of the ABI.

## Development approach

This collection is developed with LLM assistance (ChatGPT) under the
maintainer's direction. Generated code is held to the same standard as any other
contribution: it must come with thorough tests, and before it is committed it
must build and pass the test suite on Linux and FreeBSD virtual machines. See
[Testing and validation](#testing-and-validation).

## Repository layout

```text
plugins/
  example/
    models/       YANG modules, imports, and deviations owned by the plugin
    src/          provider implementation
  kea/            Kea DHCPv4/DHCPv6 provider and deployment guide
  frr/            FRR-native provider and mgmtd integration (in progress)
  rib/            RFC 8431 schema and in-progress native backend
  vpp/            Linux-only VPP ownership safety architecture
  system/         RFC 7317 provider and platform implementations
pam/              PAM adapter and recovery-first installation guide
tests/            collection-wide loader and contract tests
```

Each production plugin should have its own directory under `plugins`, keep its
normative YANG files under `models`, and embed the exact source bytes returned
through `DangYangSourceV1`. Platform-specific implementations should live below
that plugin rather than in common server code.

Every plugin is required to build and pass native tests on both Linux and
FreeBSD. Network-facing tests must create disposable isolation and must never
attach a host LAN interface. See `plugins/kea/README.md` for the reference
network-namespace and VNET-jail pattern.

New provider code must prefer programmatic library, kernel, socket, or daemon
APIs over invoking command-line tools. If no suitable interface exists, the
exception must be documented and use fixed validated argv without a shell,
with explicit failure and rollback tests. This includes investigating netlink
on both Linux and FreeBSD before adding command-driven route or interface code.
The live inventory and ordered removal work are maintained in
[`COMMAND_EXECUTION_AUDIT.md`](COMMAND_EXECUTION_AUDIT.md).

## Build and test

Install the complete collection's build dependencies first. PAM development
headers are required even when testing another provider because the default
build includes `pam_dangd`, and `libsystemd-dev` is required on Linux for the
system and NTP providers:

```sh
# Debian/Ubuntu
sudo apt install build-essential cmake ninja-build git pkg-config \
  libxml2-dev nlohmann-json3-dev libpugixml-dev libgtest-dev libpam0g-dev \
  libsystemd-dev

# FreeBSD (PAM headers are part of the base system)
sudo pkg install cmake ninja git pkgconf libxml2 nlohmann-json pugixml googletest
```

Point CMake at either the `dang` source tree or an installed include directory:

```sh
cmake -S . -B build -DDANGD_ROOT=/path/to/dang
cmake --build build
ctest --test-dir build --output-on-failure
```

For an installed development package, omit `DANGD_ROOT` when
`dangd/plugin_api.h` is already on CMake's search path, or set
`DANGD_INCLUDE_DIR` directly.

Native Debian and FreeBSD package generation is documented in `PACKAGING.md`.
Each provider, the PAM module, and shared
documentation have separate packages. Packages install their own plugin and
models but do not enable PAM, modify sshd, configure Kea, or start dangd.

The example produces `dangd_example_external_plugin.so` on ELF systems or the
corresponding module suffix on another supported POSIX platform. Load it with:

```sh
dangd --model /path/to/root.yang --config /path/to/config.xml \
  --plugin ./build/dangd_example_external_plugin.so --check
```

## Testing and validation

- **Portable tests.** `ctest` runs plugin loader, contract, parser, translator,
  and transaction tests that need no special privileges. These run in
  [GitHub Actions](.github/workflows/ci.yml) on every push and pull request
  (Linux only).
- **Native tests.** Tests that change operating-system state are opt-in
  (`-DDANG_RIB_NATIVE_TESTS=ON`, `-DDANG_FRR_NATIVE_TESTS=ON`,
  `-DDANG_SYSTEM_NATIVE_TESTS=ON`, or `DANG_RUN_PRIVILEGED_IP_TESTS=1`) and run
  only in disposable isolation: network namespaces on Linux and VNET jails on
  FreeBSD. The `tests/run_*_native.sh` scripts drive these runs, and
  `tests/platform` holds the two-host Kea scenarios.
- **Pre-commit validation on real systems.** GitHub-hosted runners do not cover
  FreeBSD or privileged network behavior. Before a change is committed it is
  built and tested on Linux and FreeBSD virtual machines. The evidence is
  recorded in the `dang` [standards compliance ledger](https://github.com/dcornejo/dang/blob/main/docs/COMPLIANCE.md).
- **Command-execution audit.** Provider code is audited for process creation;
  see [`COMMAND_EXECUTION_AUDIT.md`](COMMAND_EXECUTION_AUDIT.md).

## Adding a model plugin

1. Create `plugins/<name>/models` and `plugins/<name>/src`.
2. Pin every implemented, imported, and deviation YANG source used by the
   plugin. Do not download schemas during daemon startup.
3. Export the highest completely implemented ABI initializer and retain the
   complete v1 prefix required by that ABI.
4. Add the module target and tests to the root `CMakeLists.txt`.
5. Test discovery, validation, action ordering, rollback, operational-data
   completeness, reconciliation, worker timeout, and worker crash behavior as
   applicable.
6. Record user-visible changes in `CHANGELOG.md`.

See the `dang` plugin author guide for the complete ownership, security,
transaction, and worker-recovery contract.

A deployment must have exactly one runtime owner for each implemented module.
Separate provider packages make that choice explicit and allow two competing
backends—such as the native RIB and FRR providers—to conflict
only with one another. Packaging does not weaken dangd's duplicate-owner check.

## Included plugins

- `example` is the minimal ABI-v1 development template. Its setup guide is
  `plugins/example/README.md`.
- `kea` implements the pinned Kea DHCPv4 and DHCPv6 YANG models through native
  local control sockets, publishes complete ABI-v5 lease and local-member HA
  operational state, and includes isolated Linux and FreeBSD interactions. Its
  ABI-v9 contract also generates complete hot-standby member candidates and
  verifies authenticated peer readback. Server and socket setup is in
  `plugins/kea/README.md`.
- `system` implements RFC 7317 system identity, hostname, clock/timezone, NTP,
  DNS, local authentication, platform state, and control RPCs. It also supplies
  the root-only verifier used by `pam_dangd`; its explicit compliance gaps are
  maintained in `plugins/system/README.md`.
- `pam_dangd` is packaged independently. Follow `pam/README.md`, including its
  recovery-first SSH/PAM procedure.
- `frr` is a deferred experimental routing provider. Its native routing,
  zebra, staticd, live interface/VRF, RIP, and RIPng work remains available for
  development, but it is not a complete or supported FRR offering. BGP is a
  hard completion requirement, and the tested FRR runtime does not expose a
  usable `frr-bgp` backend through `mgmtd`. See `plugins/frr/README.md` for the
  preserved evidence and deferral gate.
- `rib` provides the ABI-v8 RFC 8431 configuration and notification provider,
  claims the
  `routing` resource against FRR, and applies its supported route slice on Linux
  and FreeBSD. Its supported slice has native RPC, notification, reversible
  commit, operational readback, full NETCONF candidate lifecycle coverage, and
  one NETCONF session covering every implemented imperative RPC on both
  systems. Linux whole-table deletion succeeds in its disposable table;
  FreeBSD FIB 0 returns a modeled refusal while immutable kernel routes remain.
  Prefix-, attribute-, and portable nexthop-selected route updates are
  implemented, including exact weighted load-balance sets. The empty optional
  vendor-attribute extension is deliberately not advertised; unsupported
  non-portable kernel route kinds remain explicit future capability work.

## Planned plugins

- NTP development also has a bounded IPv4/IPv6 loopback-only UDP readiness
  helper. Fake-responder tests pass on Linux/FreeBSD; synchronization is a
  separate observation, and real daemon ownership/service wiring remains gated.
  A readiness-aware service decorator now feeds failed start acknowledgements
  into the existing reversible file transaction, retaining failed recovery for
  retry rather than silently replaying activation.
  The owned-foreground-process lifecycle now has seven native Linux/FreeBSD
  fixture tests for explicit start/stop/reap and failure recovery. Trusted daemon
  invocation, confinement and actual production activation remain unfinished.
  FreeBSD deployment preflight now retains a checked executable and builds
  fixed foreground argv through shared nonsymbolic-path helpers. Final native
  ntpd/chrony path-hardening suites pass on both platforms, and the actual
  FreeBSD base image passes read-only preflight. Live endpoint isolation remains open.
  A shared clock-denied jail launch boundary now passes explicit FreeBSD
  harmless-fixture tests; that initial checkpoint did not exercise a time daemon.
  Later FreeBSD live tests now pass actual base ntpd apply/rollback and recovery
  in a private loopback-only VNET. INIT startup replies mean responding, not
  synchronized. Production ABI/NMDA wiring and Linux/IPv6 live tests stay open.
  An explicit ordered ntpd NativeAdapter bridge now drives the live VNET test;
  both ntpd/chrony action adapters freeze native images and own checkpoint
  bindings. Persistent deployment registration and operational readback remain
  required before enabling the ordinary platform factory.
  A plugin-local ntpd deployment context now retains lifecycle authority and
  internal checkpoints across prepared leases. Abandoned mutations block new
  work until explicit recovery succeeds; completion leaves the daemon active.
  This foundation does not yet register a production deployment or provide
  semantic/NMDA readback.
  The context can pin a caller-defined native dependency bundle. The generic
  ABI v10 outcome contract now exists, but persistent native ownership/recovery
  registration and actual semantic readback still remain to be wired.
  Explicit bookkeeping-only recovery handoff now retains attempted native work
  across lease release; it passes controller tests and a real FreeBSD VNET test.
  This is a registration primitive, not an enabled production outcome callback.
  An explicitly supplied context adapter now bridges ordered actions and outcome
  bookkeeping to that owner. Ordinary deployment construction remains unwired.
  A separate loaded test module now registers an injected owner and exercises
  acceptance/recovery through the same ABI callbacks on Linux and FreeBSD.
  That fixture also passes with real base ntpd in a clock-denied FreeBSD VNET,
  retaining validated native resources after the setup owner is dropped.
  A reusable, nonmutating FreeBSD owner bootstrap now pins executable/child
  storage and retains confinement/probe resources; real lifecycle/recovery tests
  pass. Ordinary module policy/activation and semantic readback remain unwired.
  The loaded test module can now construct that bundle itself from retained
  confinement/probe policy, with real readiness-failure recovery validation.
  Production intent is now explicit host service/clock discipline, distinct
  from clock-denied tests. FreeBSD construction requires explicit host authority
  admission; ordinary activation and operational readback remain gated.
  Host construction also vetoes recognized competing clock agents through
  native FreeBSD snapshots; persistent service/endpoint exclusion remains open.
  A shared native advisory lease now retains cooperative clock authority through
  recovery. It is not a fence against unrelated services or privileged actors.
  Owned FreeBSD readiness additionally requires the exact procdesc child's UDP
  binding before/after probing; endpoint exclusivity and OS restart fencing
  remain release gates, not guarantees of these snapshots.
  Host authority admission and lease identity are now rechecked before each
  activation and after readiness; a construction-time decision is not reused.
  Revocation blocks starts but preserves exact owned-child cleanup.
  Controller/file tests now verify that partial compensation stays pending
  across prepared release until accepted activity can be restored with renewed
  authority; restored bytes alone do not count as completed rollback.
  The recognized-clock-agent scan also repeats around host activation, exempting
  only the exact live owned child rather than every process with its name.
  Shared Linux systemd admission can now require competing units to be
  persistently masked, loaded as masked and inactive. Native start refusal and
  mask revocation were tested on a disposable unit; NTP policy wiring and
  equivalent FreeBSD service fencing remain open.
  An explicit Linux admission factory now freezes reviewed competing units and
  retained host authority around a caller-validated lifecycle, using one scan
  budget. Disposable-mask/injected-activity tests cover revocation during start;
  this is not ordinary module registration or proof of global clock ownership.
  A native unit-bound factory now constructs lifecycle operations from that
  declared name and brackets them with canonical identity checks. Real harmless
  oneshot/alias tests pass; chronyd process identity and NTP readiness stay open.
  An explicit verified-chrony factory now adds trusted file/command/unit policy
  and live executable/argv/UID snapshots with stable MainPID checks. Refusal and
  portable lifecycle tests pass. Explicit Type=exec also supports builds without
  systemd notification; a private real chronyd starts, passes identity checks and
  stops with clock control denied. Retained process authority, production
  readiness and ordinary production registration remain open.
  An opt-in private-network test now observes a correlated stratum-8 NTP reply
  and readiness-failure compensation on real chronyd. Production endpoint
  ownership and semantic readback remain gated; the test
  never exposes NTP on a lab or management interface or adjusts a clock.
  An explicit owning ready-chrony factory now places admission outside the entire
  verified start/probe/final-observation step. Native mask revocation after a
  valid reply is rejected; stop confirmation remains possible after wrapper
  revocation. Caller-supplied endpoint authority and normal registration are
  still mandatory; this is not an automatically safe production owner.
  A shared parser now checks all UID/GID slots and exact supplementary groups;
  the strict root profile requires an empty supplementary set and user/PID
  namespace equality with the trusted inspector, plus exact cgroup-v2 membership
  matching the service manager's bracketing ControlGroup. All 69 local groups and 34
  selected groups per Linux/FreeBSD pass, with explicit Linux
  clock-denied live credential/readiness checks. The verified/readiness factories
  now retain one process-instance token across the active period, refusing
  replacement during probes and requiring original-process exit before release
  after inactivity. Its cgroup directory/root and reader cgroup namespace are
  also pinned; same-path recreation or reader namespace drift refuses. This is
  not full endpoint/process authority or production
  readiness; bootstrap association and mutable execution metadata remain separate.
  Shared UDP binding inspection now also supports Linux retained pidfds, with
  native IPv4/IPv6 ownership/refusal tests on Linux and FreeBSD. This is a
  provenance foundation. Verified Linux readiness now brackets the mandatory
  trusted probe with same-token UDP binding snapshots and full process checks.
  Local 69 groups, 36 selected groups and 26 verifier cases per native OS pass;
  clock-denied Linux live readiness/compensation passes. This is not production
  endpoint authority: exclusivity, network-namespace and response attribution
  remain outstanding.
  The Linux token also retains its captured network namespace object, refusing
  observed drift around process/socket inspection. This is continuity after
  capture, not intended namespace policy or socket/reply attribution.

- `ntp` has a pinned, schema-validated RFC 9249
  `ietf-ntp@2022-07-05` foundation, a side-effect-free configuration parser and
  dependency-ordered English delta planner, and a development-only ABI-v10
  loadable target. The target enables only its implemented portable model
  features and now acknowledges explicit outcomes with validation/checkpoint
  guards; unresolved native recovery is refused rather than dropped. Production
  registration/readback remain disabled. It claims the same generic exclusive
  `ntp` resource domain as the
  RFC 7317 `system` provider, and selects only chrony on Linux or base ntpd on
  FreeBSD through a typed per-transaction adapter contract. Per-action rollback
  checkpoints and strict daemon-choice errors are implemented. Linux also has
  a tested, side-effect-free RFC 9249-to-chrony configuration and key-file
  translator whose daemon-specific semantic checks run during validation.
  Ordered native action wiring is tested with explicitly selected disposable
  Linux files/services. Ordinary file/service mutation and operational
  readback still fail closed, and
  FreeBSD now has a tested base-ntpd unicast translator with exact semantic
  refusals wired into validation and a service-bracketed single-file
  compensation coordinator tested on Linux and FreeBSD with injected services.
  Shared pinned launch/exit APIs are also tested with harmless processes on
  both platforms, without relying on dangd's child-signal policy. Real ntpd
  readiness/lifecycle/action wiring/readback are still pending.
  It is not installed or packaged yet;
  see `plugins/ntp/README.md`.
