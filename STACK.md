# Static stack evidence

Snipfit 1.7 adds an independent compiler-evidence gate. It is free under Apache 2.0, runs locally and does not require a server, token, hardware or Python.

## Two modes

**Per-function frames**: build with GCC or Clang's `-fstack-usage`, then point Snipfit at the clean, single-target output directory:

```sh
snipfit stack build --frame-limit 512 --json stack.json --snapshot stack.tsv
```

The scanner walks `.su` files, reports each function's declared frame size and qualifier, ranks large frames, and fails on any known frame above the budget. Unbounded dynamic frames are incomplete, even if the compiler reports a small fixed portion. Missing artifacts are errors, not zero stack. Do not scan a mixture of boards or stale builds. Stack-frame sizes are not a physical peak stack measurement.

**Reviewed GCC call chains**: build with `-fstack-usage -fcallgraph-info=su` (check toolchain version and emitted `.ci` files; LTO may change when or whether GCC emits these). A tab-separated policy lists task/function root symbols and their budgets, reviewed edges for dispatch and explicit conservative external leaf bounds. Use exact GCC graph node titles (may be mangled names).

```text
# Tabs between the fields
reviewed
root	task_main	1024
external	rom_read	64
edge	task_main	driver_callback
```

```sh
snipfit stack build --policy stack-policy.tsv --frame-limit 512 \
  --json stack.json --snapshot stack.tsv --summary summary.md
```

The longest reachable call chain sums the compiler frame values rather than summing mutually exclusive sibling calls. The report includes the chosen chain. Missing/ambiguous frames, cycles/recursion, unbounded dynamic frames or an unreviewed graph cannot prove a bound. The `reviewed` marker means **the engineer has reviewed completeness**, not that Snipfit verified it. Manually include indirect calls, assembly, prebuilt libraries, task entry points, interrupt nesting/preemption, architecture ABI and context-save overhead. External bounds represent reviewed whole leaf usage; a non-leaf needs explicit edges and compiler evidence. GCC may optimize tail calls or omit graph edges; conservative estimates can overcount or undercount if the graph is not complete. Use actual hardware high-water marks and relevant workloads for runtime acceptance.

### Exit status

| Code | Meaning |
|---:|---|
| 0 | All supplied evidence and configured limits pass |
| 1 | A known frame or root exceeds a configured limit |
| 2 | Incomplete evidence (e.g. unbounded frame, unresolved call chain) |
| 3 | Invalid input or missing required artifacts |

When both a known overage and incomplete evidence exist the status is OVER; JSON retains the unresolved count and reasons. Frame-only mode does not claim a root-level bound. No per-PR runtime or whole-firmware safety guarantee is implied.

### CI

Use the same pinned compiler, flags, board and configuration as your firmware build. Add the flags to a reviewed build profile. Some GCC LTO configurations and vendor compilers will require a separate evidence build or supported stack artifacts; do not claim that a different build represents the exact released binary without verification. Put the policy on the trusted base branch, then copy it into a protected staging path before building untrusted candidate code.

```sh
snipfit stack "$BUILD_DIR" --policy "$TRUSTED_STACK_POLICY" \
  --frame-limit 512 --json stack.json --snapshot stack.tsv
```

Use the optional `stack-root`, `stack-policy` and `stack-frame-limit` GitHub Action inputs, or run this command in any CI system. The comparable baseline and head builds are still required for flash/RAM gates. Keep stack JSON/TSV alongside the build's firmware snapshot.

## Fleet dashboard

A team can place immutable ledgers for multiple repositories in one shared, private directory. Each ledger should have stable target identities and use a full commit SHA (or SHA plus build profile). Capture the firmware and optional stack snapshot from the same build.

```sh
snipfit pr snapshot build --regions memory-policy.txt --out build.tsv
snipfit stack build --frame-limit 512 --json stack.json --snapshot stack.tsv
snipfit pr record build.tsv /srv/firmware-ledger/sensor-fw "$COMMIT_SHA" --stack stack.tsv
snipfit pr fleet /srv/firmware-ledger --out /srv/private-dashboard/index.html
```

Run the generator after trusted CI publication. A single HTML document contains project/target summaries, recent image history, region limits and deltas, stack evidence status, search, status filters and top symbol changes. It works offline and can be served on an existing authenticated static server. It reads up to 200 project ledgers, up to 60 revisions per project per page and 12,000 target records. Full history stays in the ledger; serialize writers, retain your backups and permissions. Attach one stack summary per project revision (use separate per-board ledgers when stack evidence differs by board). A missing stack report is shown as NOT MEASURED. Snapshot records are immutable within a trusted filesystem, not cryptographically signed or tamper-proof. The dashboard itself has no accounts, RBAC, authentication, database, push ingestion or live hardware telemetry. Use the organization's existing artifact store and access controls. Do not publish proprietary symbol names or snapshots to a public host.

The public fleet demo uses bundled compiled fixtures, explicitly not an enterprise production dataset. The CI suite also includes a pinned Grbl AVR optimized non-LTO evidence build (`stack-firmware-test.sh`), which tests actual compiler frames and deliberate budget rejection. This independent evidence build is not the previous LTO recovery result.
