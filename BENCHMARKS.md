# Firmware benchmark results

## Independent v1.6 rebuild and governance run

[All five upstream CI jobs passed](https://github.com/priiyanshuraj/snipfit/actions/runs/52511233017). These are packaged-image measurements from a separate clean checkout of each pinned source and selected patch, rather than the isolated strict recovery run below.

| Firmware | Baseline | Candidate | Saved |
|---|---:|---:|---:|
| Klipper | 33,142 B | 29,388 B | 3,754 B (11.33%) |
| ArduinoISP | 4,848 B | 4,580 B | 268 B (5.53%) |
| Grbl | 29,738 B | 28,430 B | 1,308 B (4.40%) |
| MicroPython minimal | 66,416 B | 63,816 B | 2,600 B (3.91%) |
| StandardFirmata | 13,484 B | 13,010 B | 474 B (3.52%) |

[Native SDK CI](https://github.com/priiyanshuraj/snipfit/actions/runs/52510825933) passed Zephyr, ESP-IDF, PlatformIO and STM32Cube build-artifact tests, plus the composite action. The stack and fleet regression suite uses compiler-produced evidence and compiled fixtures, **not new physical-board measurements**. See [STACK.md](STACK.md).


## Guided search on five firmware builds

[Recorded workflow](https://github.com/priiyanshuraj/snipfit/actions/runs/52479856314) · [Exact code](https://github.com/priiyanshuraj/snipfit/tree/bf992165c5af57119aab89c06d89b6b88a7777c3) · [Regression suite](https://github.com/priiyanshuraj/snipfit/actions/runs/52479856339)

Each project started with compiler optimization, section splitting and link-time garbage collection. Four also used LTO. Snipfit ran 36 configurations per target including the starting configuration. It repeated the smallest passing choice from a fresh checkout. The benchmark asks for at least **one byte** and reports which projects cleared 10%. This records smaller improvements while keeping misses visible. To require a minimum reduction in your own project, use `snipfit recover 10% --method guided --strict --max-trials 36`.

| Firmware | Original flash | Selected flash | Saved | Static RAM before → after |
|---|---:|---:|---:|---:|
| Klipper | 33,160 B | 29,380 B | **3,780 B (11.40%)** | 408 → 408 B |
| ArduinoISP | 4,848 B | 4,580 B | 268 B (5.53%) | 493 → 493 B |
| Grbl | 29,738 B | 28,430 B | 1,308 B (4.40%) | 1,633 → 1,633 B |
| MicroPython minimal | 66,416 B | 63,812 B | 2,604 B (3.92%) | 2,504 → 2,500 B |
| StandardFirmata | 13,484 B | 13,010 B | 474 B (3.52%) | 1,016 → 1,016 B |

### Where the savings came from

The Klipper build for ATmega2560 measured 33,160 B with its original `-O2`, LTO and section garbage collection. Trial 4 changed only the optimization level to `-Os` and reached 31,010 B. Combining that with shared AVR function prologues and relaxed calls produced 29,432 B. Adding `-fno-move-loop-invariants` reduced the span by another 52 B. The winning flags saved **11.40% versus the original profile** and **5.26% versus the size-only trial**. The latter is an intermediate trial. No inference about a universal savings rate follows from this matrix.

An early Klipper experiment changed by two bytes on repeat. The build embeds a version timestamp. The recorded experiment fixes the upstream Python build clock to 2025-01-01 UTC for both the reference and all candidates. The image digest gate still applies. Different hosts and compiler versions can produce different sizes.

### What the verification exercised

| Target | Emulated checks | Coverage boundary |
|---|---|---|
| MicroPython minimal, Cortex-M4 | Execute from the Thumb reset vector with the initial stack from flash. Check 54 expression results across 18 independent boots, including indexing, arithmetic and bit operations. Compare REPL output from the first prompt. | Modeled clock readiness and serial registers. No long-running heap stress or physical clocks. |
| Grbl, ATmega328P | Check the banner, query parser state, switch relative and absolute modes, query each state and reject an invalid command. | No motion, spindle, endstop or pulse timing validation. |
| Klipper, ATmega2560 | Execute the linked image in AVR8js. Exercise the data-register-empty interrupt, capture the six bytes written to UART0 and verify frame structure, CRC and equality. | UART register writes in the model. Electrical signaling, host communication after startup and motors are untested. |
| ArduinoISP, Uno | Verify STK500 sync, programmer ID, parameter query, malformed terminator and resynchronization. | No SPI programming of another board. |
| StandardFirmata, Uno | Query protocol version, firmware identity, analog mapping and pin capabilities. | No live sensors, actuators or I²C peripherals. |

The first three targets use upstream Makefiles. The two Arduino sketches use the pinned upstream sources and our [GNU Make harness](arduino.mk) with `-Os`, LTO and linker garbage collection. The harness supplies Arduino-style declarations and the Uno core. It is a reproducible benchmark build, with no claim of identity to every Arduino IDE version. Those patches target the harness. Constituent revisions are recorded in [arduino-bench.sh](arduino-bench.sh) and the workflow artifacts.

The strict gate checks baseline repeatability, exact transcript equality, static RAM, configured tests and a clean rebuild. A confirmed result must reproduce the selected flash image's SHA-256. Comparing a winner with its repeat does not imply that the candidate and original have identical machine code. Physical timing, power, stack high-water marks and equivalence for untested inputs remain open. [Compare real fixture readings](RECOVERY.md#compare-timing-current-and-stack-against-the-same-board).

### Reproduce

Use an isolated Linux runner with the packages from [bench.yml](.github/workflows/bench.yml), Node/npm for Klipper, and the upstream projects' build dependencies. Build Snipfit with `make` and run any of the following commands.

```sh
bash benchmark.sh grbl
bash benchmark.sh micropython
bash benchmark.sh klipper
bash benchmark.sh isp
bash benchmark.sh firmata
```

The scripts fetch the pinned sources and run their builds. Klipper uses AVR8js 0.21.0 with npm lifecycle scripts disabled. For each target, inspect `.snipfit/bench/<target>/` or its workflow artifact for the profile, measured results, transcript files and a confirmed patch. A run without a confirmed patch can still be a valid negative result. Use a fresh output directory for independent experiments.


## Eigen 3.4.0, GCC 14.2.0, x86-64 Linux

These are measurements of a fixed-size estimation kernel, not an entire firmware product. The harness links a freestanding ELF and runs the same compiled kernel object against an independent scalar double-precision reference. There are 4,096 deterministic input sets per variant per passing run. Each of six outputs must be finite and within 0.000002 absolute error. The optimizer changes one flag from -O3 to -Os. Both variants already use section splitting and linker garbage collection.

| Virtual configuration | Original flash span | Selected span | Recovered | Repeat |
|---|---:|---:|---:|---:|
| Scalar | 2,424 B | 1,410 B | 1,014 B | 1,410 B |
| SIMD | 1,508 B | 842 B | 666 B | 842 B |

[Recorded trial report](eigen-report.json). Static RAM in this isolated kernel was zero. Runtime stack, performance and energy are unmeasured. This benchmark demonstrates discovery and verification. The same size result is obtainable by setting -Os directly.

Run `make && bash eigen-bench.sh` with Eigen 3.4 installed. Set EIGEN_ROOT to the directory containing Eigen/Core. Results may vary with toolchain versions. The script checks for positive savings on both targets and fails if the size recipe does not improve both.

## Synthetic tests

`make test` includes a 32 KiB request against a deliberately constructed module with 48 KiB of unreachable read-only data. It also checks an impossible 32 KiB request on a much smaller image, real linker overflow, untrusted results from a simulated probe, serial I/O through a pseudoterminal, and a local bare Git remote with a mock GitHub CLI. These are correctness tests. They do not establish typical production savings, real device behavior or live PR delivery.

## Pinned upstream experiments

Run on an isolated, unprivileged runner with Git, Make, Bash, jq and the appropriate toolchains. These operations download upstream sources and run build scripts.

- `bash benchmark.sh grbl` uses Grbl at 40eb439bf2afc4c6f3003836c396e183ba72c45b with AVR GCC and avr-libc.
- `bash benchmark.sh micropython` targets the minimal port at ecfdd5d6f9be971852003c2049600dc7b3e2a838 with ARM GNU Embedded and newlib.

### Measured upstream results

[GitHub Actions run 52468806440](https://github.com/priiyanshuraj/snipfit/actions/runs/52468806440) ran both pinned builds at [9538a99](https://github.com/priiyanshuraj/snipfit/commit/9538a991d080343e80c2426c5ae33f3abca256ef). Each search tried eight configurations including the baseline, with a minimum target of one byte of flash savings.

| Project | Compiler | Original flash | Selected flash | Static RAM | Outcome |
|---|---|---:|---:|---:|---|
| Grbl on ATmega328P | AVR GCC 7.3.0 | 29,738 B | 29,066 B | 1,633 B | Saved 672 B on clean repeat |
| MicroPython minimal | ARM GCC 13.2.1 | 66,416 B | No patch | 2,504 B | No size change across eight builds |

Grbl's selected change added `-mcall-prologues`. The solver prefers fewer edits, then lower combined flash. Adding `-mrelax` too reached 28,624 B in a trial. That two-edit candidate saved more space, but only the winning single edit received a clean confirmation.

For MicroPython, every combination measured the same flash and static RAM. This includes the two build-mode settings and linker option found by the text scanner. The experiment gives no evidence of a size improvement for those choices. It cannot rule out savings with different changes.

[Workflow](.github/workflows/bench.yml) · [Runner](benchmark.sh). These cross-build checks verify artifacts, required symbols and size. They do not run on silicon, verify motion or interpreter behavior, or measure speed, power or stack. Use a project-specific lab suite before deployment.

## Traced GCC experiments on optimized upstream builds

Historical 16-configuration run. Use [its original benchmark script and workflow](https://github.com/priiyanshuraj/snipfit/tree/6a54d5961007dbd6787078d7f4e7e7170697c675) for this section.

All three projects were pinned by commit in that revision. The workflow runs on Ubuntu 24.04. Each search tries up to 16 configurations including baseline and repeats the smallest passing result in a clean directory. The target is one byte of flash per project. The measurements below are flash address span and static RAM span. Search is bounded. Re-run on your own target before drawing conclusions.

[GitHub Actions run 52473792537](https://github.com/priiyanshuraj/snipfit/actions/runs/52473792537) at [6a54d59](https://github.com/priiyanshuraj/snipfit/commit/6a54d5961007dbd6787078d7f4e7e7170697c675) · [Regression suite](https://github.com/priiyanshuraj/snipfit/actions/runs/52473792545)

| Project | Baseline flash | Selected flash | Flash saved | Static RAM before → after |
|---|---:|---:|---:|---:|
| MicroPython minimal | 66,416 B | 64,556 B | **1,860 B (2.80%)** | 2,504 → 2,500 B |
| Grbl | 29,738 B | 28,624 B | **1,114 B (3.75%)** | 1,633 → 1,633 B |
| Klipper | 33,162 B | 30,214 B | **2,948 B (8.89%)** | 408 → 408 B |

- **MicroPython minimal, Cortex-M4**. All 134 original compilation calls used `-Os` and section splitting. The original link called ld directly. Snipfit retained a native startup object, switched to the reviewed GCC link command and used LTO. The ARM harness checks the initial stack and Thumb reset address, loads ELF segments, enters `main` and compares three arithmetic expressions and prompts in the REPL. It models USART registers. Reset code, flash programming and board peripherals are outside this test.
- **Grbl, ATmega328P**. All 18 original compilations used `-Os` and LTO. The selected pair shares AVR function prologues and relaxes calls. The simavr test compares the startup banner through UART. Motion, acceleration limits, spindle and endstops are untested.
- **Klipper, ATmega2560**. The winning combination used `-Os` and `-mrelax`. The baseline already uses `-O2`, LTO, split sections and linker GC. simavr stalled after one UART byte on this setup. The check stops at that first write, identifies the six-byte startup frame in simulated SRAM, validates framing and CRC, and compares the queued bytes against the baseline. Full UART delivery, host interaction and motor control remain untested.

Reproduce the historical result using the packages listed in [the archived workflow](https://github.com/priiyanshuraj/snipfit/blob/6a54d5961007dbd6787078d7f4e7e7170697c675/.github/workflows/bench.yml), then run `make` and `bash benchmark.sh micropython`, `bash benchmark.sh grbl` or `bash benchmark.sh klipper`. The two upstream ARM and Klipper builds use Python tooling. That revision used C++ for Snipfit and both emulation harnesses. GitHub Actions stores the profiles, machine-readable results, transcripts, and any confirmed patch under the corresponding bench artifact. Exact spans can change with toolchain versions and embedded build metadata.
