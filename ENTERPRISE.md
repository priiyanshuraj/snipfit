# Firmware resource governance

Snipfit runs on your own runner. No service account, collection server, firmware upload or hardware agent is required for static analysis. The same C++ executable works in GitHub Actions, GitLab CI, Jenkins, Azure Pipelines and local terminals on a Linux C++20 toolchain. Run the trusted SDK build as before.

## Every pull request

```yaml
# After building the base revision:
- uses: priiyanshuraj/snipfit@main
  with:
    mode: snapshot
    root: build
    regions: memory-policy.txt
# Build a clean PR candidate using the same board, SDK and configuration.
- uses: priiyanshuraj/snipfit@main
  id: firmware
  with:
    root: build
    max-growth: '256'
    max-writable-growth: '64'
```

The action copies the base's region policy outside the checkout and compares the submitted PR against it. It reports image and writable allocation deltas, section and symbol attribution, physical address-range limits, incompatible targets and unmapped bytes. The snapshot and compare step must run on the same runner or explicitly transfer the snapshot and region policy. Require the check in your repository branch rules. Use a reviewed commit SHA in production. The default action requires no write token. For an untrusted fork, isolate both builds on an ephemeral runner with no secrets. A same-job build that executes arbitrary contributor code cannot be a tamper-proof policy authority; for high assurance, isolate build and comparison jobs and transfer artifacts through a controlled, verified boundary.

## Region budgets

Place a reviewed `memory-policy.txt` in your build configuration (or pass an explicit path). Each non-comment line is:

```
TARGET REGION MODE ORIGIN CAPACITY MAX_GROWTH
```

Examples for a single STM32F401RE application:

```text
* flash_load load 0x08000000 512KiB 256
* sram_alloc writable 0x20000000 96KiB 64
```

These are example board memory amounts, not default product budgets. Limit the region to your real application partition, boot reservation or linker configuration. Target selects a discovered artifact ID, board label or wildcard `*`. Names must be unique per artifact. Modes:

- `load`: physical load-address ranges of nonempty ELF PT_LOAD segments.
- `runtime`: virtual-address ranges of all allocated ELF sections, including code in RAM.
- `writable`: virtual-address ranges of statically allocated writable sections. ELF write flags are not physical RAM designations: some ARM linker sections in flash carry SHF_WRITE. Use `runtime` regions for both flash and SRAM when mapping those layouts.

Configure **all** relevant ranges in each mode used. Unmapped bytes are reported with zero capacity and fail the policy. The occupied span from each region origin and union of used bytes are checked separately, including per-PR growth. Overlapping definitions within a mode are rejected; explicitly model distinct alias address ranges rather than assuming the address map is flat. Do not claim a combined SRAM capacity for ESP32's aliased or shared banks without an accurate reviewed map. ESP-IDF app partition caps are detected from its compiled partition table. Linker and package limits remain essential.

Direct ELF paths are accepted by the generic adapter even for non-.elf extensions (e.g. Keil AXF or IAR OUT **if** the output is a supported little-endian static executable with section tables). The generic adapter can scan .elf/.axf/.out with explicit selection. Proprietary IAR/Keil compiler and linker script behavior is not validated. FreeRTOS and NXP SDK GNU ELF output can be inspected via the generic adapter, but vendor-specific automatic discovery is not implemented.

```sh
snipfit pr snapshot build --regions memory-policy.txt --out base.tsv
# clean build of candidate
snipfit pr snapshot build --regions memory-policy.txt --out head.tsv
snipfit pr compare base.tsv head.tsv --max-growth 256 --max-writable-growth 64 --json report.json
```

Snipfit v2 snapshots retain allocated section sizes and named function/object sizes. This provides a ranked symbol diff with matching section names, and JSON (up to 200 largest entries per target). Symbols with overlapping aliases and inlined code cannot be perfectly attributed; the deltas are diagnostic clues, not proof of source-level causation. Stripped builds still have totals but missing symbol evidence is explicitly reported. AVR linker-relaxation flag changes are allowed while machine/class and all other flags must match. V1 snapshots can be read for total comparisons, but re-snapshot both sides for region policies and attribution.

## Stack evidence and multi-project fleet

The Apache-2.0 core includes compiler-frame evidence and reviewed GCC call chains with fail-closed limits. Team ledgers can be aggregated into one offline searchable dashboard with latest stack status, trends, regions and symbol deltas. No account or paid service is required. [Setup and limitations](STACK.md) · [Comparison](COMPARE.md).

## Local timeline

```sh
snipfit pr record base.tsv .firmware-history base-commit
snipfit pr record head.tsv .firmware-history head-commit
snipfit pr history .firmware-history --out firmware-history.html
```

Store the ledger on your internal CI artifact store or persistent runner. Use target-specific histories for unrelated configurations. A revision ID cannot be overwritten with differing snapshot content. Recording order determines the timeline, so serialize writes through your CI and store full commit IDs. The standalone HTML dashboard shows image usage, per-revision deltas and region utilization. No JavaScript, external service or source code upload. Keep snapshots private when symbol names reveal proprietary implementation details. The ledger has no enterprise access controls, distributed database or tamper-evident signatures; use your existing storage permissions and backup policy.

## Native recovery

Use the existing strict guided Make/GCC recovery for automatic flag discovery. The SDK-independent native variant runner is for approved source or build-configuration changes. It uses the same artifact adapter and region policy as PR analysis, and tests candidates in clean copies of Git HEAD. No changes are applied or published automatically.

```text
adapter zephyr
root build
regions memory-policy.txt
build west build -b YOUR_BOARD -d build .
test YOUR_TEST_COMMAND
oracle YOUR_DETERMINISTIC_SIMULATOR_OR_HIL_COMMAND
variant compact prj.conf | CONFIG_SPEED_OPTIMIZATIONS=y | CONFIG_SIZE_OPTIMIZATIONS=y
goal 512
```

The build, test and oracle commands are trusted executable configuration. The oracle must actually exercise the measured firmware and emit stable, nonempty behavior output. Configure SDK dependencies outside Git archive (submodules are not included). Each candidate can have multiple exact text replacements sharing a name; only declared variants are evaluated. Use unique anchors, no unrelated features disabled, and a representative test. Each passing trial must save at least `goal` bytes on every target, have no writable growth, meet the region/partition policies, pass the test and produce identical repeated oracle output. A winner is rebuilt and tested again from a clean tree; the packaged image (or full ELF when no package is known) must match its SHA-256. Test commands that modify measured output are rejected.

```sh
snipfit pr optimize native.plan --out recovery-results --max-trials 16
git apply --check recovery-results/fit.patch
```

Per-SDK variants can be expressed using reviewed anchors in existing config files:

| SDK | Typical configuration anchor (adapt to the actual project) |
| --- | --- |
| Zephyr | `prj.conf`, app CMake compile options |
| ESP-IDF | `sdkconfig.defaults`, app component CMake |
| PlatformIO | `platformio.ini` build_flags |
| STM32Cube | generated Makefile or CubeIDE export settings |

These are **recipe entry points**, not universal automatic compiler changes. With arbitrary vendor SDKs, the product does not yet prove that a proposed flag reaches every compiler invocation. The older guided Make/GCC engine traces actual compiler commands. Building without native hardware is possible for static measurement and simulator workloads; electrical timing, latency, power, stack peaks and safety certification require independent verification. Never run an untrusted PR on a privileged hardware test bench.

## Other CI systems

Install once in your pinned runner image (`make install`, C++20 and Make); no hosted API key is required. In separate base/head workspaces built with identical configurations:

```bash
snipfit pr snapshot "$BASE_BUILD" --regions "$TRUSTED_POLICY" --out "$RUNNER_TEMP/base.tsv"
snipfit pr snapshot "$HEAD_BUILD" --regions "$TRUSTED_POLICY" --out "$RUNNER_TEMP/head.tsv"
snipfit pr compare "$RUNNER_TEMP/base.tsv" "$RUNNER_TEMP/head.tsv" --max-growth 256 --json report.json
```

GitLab CI: use a script step, publish report.json as an artifact with `when: always`. Jenkins: run in a shell stage and archive report.json in `post { always { ... } }`. Azure Pipelines: run a Bash step and publish the report with `condition: always()`. The exit code enforces the gate (0 fit, 1 exceeded, 3 invalid input). All three use the same portable CLI; these snippets are not live-validated on each proprietary service.

## Validation

The native CI matrix builds size-optimized upstream examples using Zephyr, ESP-IDF, PlatformIO and STM32Cube toolchains and compares a different optimization configuration. The upstream matrix re-runs five pinned firmware projects using their existing optimized settings, then checks governance on real baseline and selected images. ArduinoISP and StandardFirmata additionally exercise the independent native variant runner with the UART emulator. The tests distinguish a real artifact test from a behavior workload; no physical boards are used. See the GitHub Actions artifacts for exact measurements, PASS/OVER statuses, history pages and recovery evidence.

## Coding agents

The optional read-only stdio bridge exposes measured PR reports and recovery evidence to an MCP client supporting protocol 2025-11-25. It never executes a build or applies patches. Install Node separately if using this bridge; the firmware CLI remains standalone C++.

```json
{
  "mcpServers": {
    "snipfit": {
      "command": "node",
      "args": ["/path/to/snipfit/mcp.cjs", "/path/to/private/evidence"]
    }
  }
}
```

Copy reviewed JSON reports into that evidence directory. Tools list local filenames, return bounded size/symbol/region deltas, and summarize recovery verdicts. Path traversal and symlinks are rejected. Treat report metadata as untrusted data. This bridge has local protocol tests; it is not yet validated with every MCP host or the newer stateless protocol.
