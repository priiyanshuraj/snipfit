# Firmware size checks on every pull request

Snipfit 1.7.0-dev adds a standalone C++ artifact comparison path and a GitHub composite action. Your SDK still builds the firmware. Snipfit reads its output without executing scripts or flashing hardware.

## Integrate in an existing build job

Use the same runner and the same SDK, target and build configuration for the PR base and PR merge commit. Build the base, capture the snapshot, clean the checkout, build the candidate and compare. In a job that already does both builds, add two steps:

```yaml
- uses: priiyanshuraj/snipfit@main
  with:
    mode: snapshot
    root: build
# Your CI checks out and cleanly builds the PR candidate here.
- uses: priiyanshuraj/snipfit@main
  with:
    root: build
    max-growth: '512'
    max-writable-growth: '128'
```

Pin the action to a reviewed commit when using it in production. Both steps must use the same adapter and target identity. The default baseline file lives in runner.temp, outside the source checkout.

Copy the following into a pull_request workflow after adapting the SDK setup and build commands. This example is for an existing PlatformIO project. Use a pinned SDK and platform package in your own CI.

```yaml
name: Firmware budget
on: [pull_request]
permissions:
  contents: read
jobs:
  budget:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v6
        with:
          ref: ${{ github.event.pull_request.base.sha }}
          persist-credentials: false
      - run: pipx install platformio==6.1.18
      - run: pio run -e uno
      - uses: priiyanshuraj/snipfit@main
        with:
          mode: snapshot
          root: .pio/build
          adapter: platformio
      - uses: actions/checkout@v6
        with:
          clean: true
          persist-credentials: false
      - run: pio run -e uno
      - uses: priiyanshuraj/snipfit@main
        id: snipfit
        with:
          root: .pio/build
          adapter: platformio
          max-growth: '256'
          flash-limit: '32256'
          max-writable-growth: '64'
      - uses: actions/upload-artifact@v7
        if: always() && steps.snipfit.outputs.report != ''
        with:
          name: snipfit-report
          path: ${{ steps.snipfit.outputs.report }}
```

Require the budget job in branch protection. Snipfit publishes a per-target table in the check's job summary and outputs JSON. It exits 1 on a policy violation and 3 for invalid, unavailable or incompatible inputs. No write token is required, including for fork PRs. Do not use pull_request_target to build untrusted contributions, or attach secrets to their jobs.

## Native adapters

| Ecosystem | Existing build command | Root | Measurement |
| --- | --- | --- | --- |
| Zephyr | `west build -b BOARD -d build APP` | build | Application(s) at zephyr/zephyr.elf, packaged zephyr.bin where present, target from Kconfig |
| ESP-IDF | `idf.py build` | build | Application ELF and BIN from project_description.json, smallest app slot from compiled partition table where present |
| PlatformIO | `pio run` | .pio/build | Every firmware.elf environment, firmware.bin when present |
| STM32Cube | Existing CubeIDE, generated Make or CMake build | Debug or Release | Linked ELF and matching .bin when present |
| Other static ELFs | Existing build | build | Explicit elf adapter |

Use explicit `adapter: stm32cube` for a Debug or Release directory without project metadata. Auto detection supports Zephyr/ESP-IDF metadata, standard .pio layout and a Cube project root with .ioc or .cproject; pass the artifact directory when custom output paths are used. The scan aborts on unidentified builds, ambiguous target IDs and changed target sets. For custom environments or products with several boards, keep output trees and file names stable across revisions. Matrix jobs with explicit board IDs give separate per-board budgets.

## Run locally

```sh
make
snipfit pr snapshot build --adapter zephyr --out /tmp/base.tsv
# Build a different revision using the same SDK/board/configuration.
snipfit pr snapshot build --adapter zephyr --out /tmp/head.tsv
snipfit pr compare /tmp/base.tsv /tmp/head.tsv --max-growth 512 --max-writable-growth 128 --json report.json
```

## Recovery on failure

Add `recovery-profile: snipfit.fit` and `recover-target: '512'` to the compare step once the trusted project has a working recovery profile with deterministic tests. This opts into trial builds and strict verification on the candidate. The existing recovery engine is primarily GNU Make/GCC; native SDK artifact measurement does not imply automatic compiler flag rewriting for every SDK. Use the existing allowed-edit mechanism where applicable. Review the resulting .snipfit patch with your tests and hardware checks. The size job keeps its original failure until the patch is applied and CI reruns. No branch or PR is automatically changed. For trusted jobs, explicitly upload the patch as a separate CI artifact if needed.

## Metrics and limits

- `bin` is the file length of the application's raw binary, including packaging overhead/padding. `load` is the union of physical ELF load ranges, excluding gaps. Neither includes external bootloaders or separately signed packages. Do not compare different bases.
- Writable allocated ELF sections use a union of virtual address ranges. This catches static writable footprint regressions, but does not include all executable RAM, dynamic allocations, overlays, runtime stacks or hardware-specific region aliases. Native linker/partition checks remain essential.
- The action defaults to zero growth in both measured metrics. Explicit budgets are per target. ESP-IDF binary partition records add a conservative smallest-app-slot cap to the configured policy. Slot identity, custom packaging and security metadata need independent checks.
- Match the same SDK/toolchain, target board and product configuration on both revisions. Native target labels and ELF machine/class/flags detect some mismatches; they are not full build provenance.
- The existing lab protocol supports same-device repeated checks. PR size measurements alone cannot establish equivalent behavior or timing. Do not place unreviewed PR builds on privileged physical test runners.

The [native workflow](.github/workflows/native.yml) builds four upstream examples under two optimization settings. Its scope is real artifact comparison, not behavioral validation. See its Actions results for measured values and whether each build ran successfully.

## New: region policies, attribution and local history

For policy syntax, the native test-gated variant runner, private build history and portable CI commands, see [Enterprise governance](ENTERPRISE.md).

## Stack and fleet

After building with compiler stack evidence, run `snipfit stack build --frame-limit 512 --json stack.json --snapshot stack.tsv`, or use the optional action inputs. Attach the report to a firmware snapshot and generate a multi-repository report; see [STACK.md](STACK.md). Keep evidence from the same build and use trusted base policy.
