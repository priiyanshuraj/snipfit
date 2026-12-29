# Reproducible checks for the recovery preview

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

All three projects are pinned by commit in [benchmark.sh](benchmark.sh). The workflow runs on Ubuntu 24.04. Each search tries up to 16 configurations including baseline and repeats the smallest passing result in a clean directory. The target is one byte of flash per project. The measurements below are flash address span and static RAM span. Search is bounded. Re-run on your own target before drawing conclusions.

[GitHub Actions run 52473792537](https://github.com/priiyanshuraj/snipfit/actions/runs/52473792537) at [6a54d59](https://github.com/priiyanshuraj/snipfit/commit/6a54d5961007dbd6787078d7f4e7e7170697c675) · [Regression suite](https://github.com/priiyanshuraj/snipfit/actions/runs/52473792545)

| Project | Baseline flash | Selected flash | Flash saved | Static RAM before → after |
|---|---:|---:|---:|---:|
| MicroPython minimal | 66,416 B | 64,556 B | **1,860 B (2.80%)** | 2,504 → 2,500 B |
| Grbl | 29,738 B | 28,624 B | **1,114 B (3.75%)** | 1,633 → 1,633 B |
| Klipper | 33,162 B | 30,214 B | **2,948 B (8.89%)** | 408 → 408 B |

- **MicroPython minimal, Cortex-M4**. All 134 original compilation calls used `-Os` and section splitting. The original link called ld directly. Snipfit retained a native startup object, switched to the reviewed GCC link command and used LTO. The ARM harness checks the initial stack and Thumb reset address, loads ELF segments, enters `main` and compares three arithmetic expressions and prompts in the REPL. It models USART registers. Reset code, flash programming and board peripherals are outside this test.
- **Grbl, ATmega328P**. All 18 original compilations used `-Os` and LTO. The selected pair shares AVR function prologues and relaxes calls. The simavr test compares the startup banner through UART. Motion, acceleration limits, spindle and endstops are untested.
- **Klipper, ATmega2560**. The winning combination used `-Os` and `-mrelax`. The baseline already uses `-O2`, LTO, split sections and linker GC. simavr stalled after one UART byte on this setup. The check stops at that first write, identifies the six-byte startup frame in simulated SRAM, validates framing and CRC, and compares the queued bytes against the baseline. Full UART delivery, host interaction and motor control remain untested.

Reproduce using the packages listed in [the workflow](.github/workflows/bench.yml), then run `make` and `bash benchmark.sh micropython`, `bash benchmark.sh grbl` or `bash benchmark.sh klipper`. The two upstream ARM and Klipper builds use Python tooling. The Snipfit engine and emulation harnesses are C++. GitHub Actions stores the profiles, machine-readable results, transcripts, and any confirmed patch under the corresponding bench artifact. Exact spans can change with toolchain versions and embedded build metadata.
