# Recovery and lab checks · 1.2.0-rc.1

## What can I try without touching my branch?

The preview installer puts the executable at `~/.local/bin/snipfit-rc`. Examples below use the shorter name `snipfit` for a source build on PATH. All operations use a trusted, clean Linux Git checkout. Discovery uses Git to read the current commit without running build, test or lab commands.

```sh
snipfit discover
snipfit init
snipfit recover 32KiB --preview
snipfit recover 32KiB
```

Run the first command with no profile for a build-file scan. When `snipfit.fit` exists the same command includes its rules. Setup needs a built ELF. Verify the flash and RAM origins and budgets against your board, supply a reproducible build and a real test command, then press Enter at the file prompt to use automatic discovery alone. The build script has to work from a clean archive. For a named profile use `snipfit recover 32KiB release.fit`. The recovery target means at least 32 KiB less flash **on every board** relative to its measured baseline. Static RAM and optional package limits still apply. Use `snipfit run release.fit` with declared alternatives and absolute budgets if the original firmware cannot link.

To exercise automatic source discovery in this repository, use `./snipfit discover auto.fit` then `./snipfit recover 512 auto.fit`. This fixture permits an existing compact checksum implementation in two places. Both boards have 512-byte RAM limits in this example. The separate `demo.fit` deliberately uses a tighter Plus limit and an explicitly permitted queue change. In a downloaded archive, initialize a disposable Git checkout before testing the repository profiles. The self-contained `snipfit demo` works without that step.

## Boundaries of discovery

| Input | Proposed experiment |
|---|---|
| Make and CMake flag lines, build_flags | Try size optimization and missing function/data sections where recognized |
| Simple GNU driver LDFLAGS assignment | Try linker garbage collection |
| Explicit function sections with no LTO directive on the matched line | Try LTO. Verify compile and link flags in build output |
| AVR GCC | Try shared prologues or short calls in recognized commands |
| CMake Release, Zephyr or ESP-IDF settings | Try recognized size presets or explicit Zephyr LTO alternatives |
| Explicitly scanned C or C++ files | Switch literal uppercase `#define NAME_TINY 0` or `NAME_COMPACT 0` to 1 |

To limit discovery, add one or more lines such as `scan Makefile` or `scan src/checksum.cpp`. Specifying any scan paths replaces the default search. A source scan is explicit opt-in to try **all** matching suffixes in that file. For fine control use declared `change` entries with plain `fit` or `run`. Automatic recovery combines those entries and applicable discoveries. Never approve changes to critical behavior based on size alone.

Matching is line-based. It cannot resolve conditional branches, toolchain overrides, effective Kconfig selections, or semantic equivalence. Audit the preview and verify capabilities in tests. It does not invent algorithms, silently shrink buffers or remove logging. At most 16 edits including declared edits, 64 boards and 12 configurations by default. Increase the cap with `--max-trials`. Complete refers only to the enumerated candidate combinations, including failed builds. The best passing candidate is chosen by fewest edits then lowest combined flash among trials run. Check the log for incomplete trials. Results are specific to your compiler, configuration and tests.

## What counts as evidence?

The results directory includes `report.json` with candidate bit values, status per attempt, selected changes, measured deltas and coverage. The clean confirmation must match image sizes and pass the tests again. This confirms measured sizes and checks, not byte-for-byte reproducibility or functional equivalence. Inspect `review.md` and `fit.patch`. Snipfit runs `git apply --check` before accepting a patch. No automatic install or merge occurs.

**Optional GitHub integration.** Only add `--draft-pr main` when you want to push a new branch to origin and open a GitHub draft. Use a trusted repository with an authenticated GitHub CLI, configured Git identity and the intended base branch. The command creates a temporary detached worktree, applies the confirmed changes, commits, pushes and sends the review summary. It does not upload the lab logs. A failed PR request can leave the pushed branch on origin. Only simple base branch names are supported. Without this flag Snipfit never invokes Git push or gh. Your own build, Git hooks and test scripts have the privileges of their runner. Temporary folders are not sandboxes.

## Bring your own lab

```sh
./snipfit recover 512 lab.fit --hardware
```

This command runs the **simulated** adapter. It verifies the interface and limits without accessing hardware. To use your own supervised lab, replace the simulated command and board definitions in a profile you control.

```text
probe sh ci/measure.sh
limit latency_us 500
limit current_ua 2500
limit stack_bytes 512
```

The example limits are arbitrary. Choose them from product requirements. Both the profile and explicit `--hardware` switch are required. For each fitting build and confirmation, tests run first. Your adapter receives SNIP_BOARD, SNIP_ELF, SNIP_SHA256, SNIP_MASK, SNIP_COMMIT and SNIP_NONCE. It owns device selection, deployment, independent image verification and measurement. Keep diagnostics on stderr. Return one whitespace-separated pair per line on stdout, with exactly these fields plus all configured metrics.

```text
nonce <current trial identifier>
board <configured board name>
device <stable physical identifier>
sha256 <independently verified ELF digest>
latency_us 391
current_ua 2140
stack_bytes 384
```

Every reading must be a nonnegative decimal integer in the named units and at most the declared limit on both runs. Device ID must repeat. A timeout, missing or duplicate reading, wrong board, stale nonce, wrong digest, mutation of the ELF or package, or adapter failure disqualifies that trial. An adapter can lie or echo its inputs. This is a trusted-runner protocol with no remote attestation. Keep lab access restricted. Never expose a privileged runner to unreviewed code.

For serial transport, call the installed executable from your adapter, for example `snipfit serial /dev/ttyUSB0 115200`, only on a **dedicated compatible controller**. Opening a serial port can reset some boards. The implementation requests 8N1 raw mode, flushes old input and sends one ASCII line `SNIPFIT/1 NONCE BOARD`. The controller must return the fields above followed by a separate `END` line within 20 seconds. It must bind the reported digest to the measured deployment using your fixture's own records. The serial command does not flash or select a firmware image. Standard board consoles do not implement this protocol. The PTY test is a protocol exercise only.

## Compare timing, current and stack against the same board

On a supervised fixture, add these settings to a profile with an in-budget baseline and a trusted `probe`. Keep the existing absolute limits. Choose limits and tolerance values appropriate to your product.

```text
samples 3
growth latency_us 2
growth current_ua 0
growth stack_bytes 0
```

This example permits up to 2% more latency and no increase in current or stack. Each metric needs its own `limit`. Percentages are integers from 0 through 100. A zero baseline permits only zero. A `growth` line adds a baseline hardware measurement to a recovery run. Snipfit requires the same device identifier across baseline, candidate and confirmation. Run with `--hardware`. For a traced project with output checks, run the following command.

```sh
snipfit recover 10% --method guided --strict --hardware --max-trials 36
```

Each measurement calls the adapter 1–20 times (default 1), passing a fresh nonce and one-based `SNIP_SAMPLE`. Every sample must satisfy the absolute limits. The maximum per metric is compared to the maximum on the baseline, with any fractional allowance rounded down. Every passing candidate and its clean repeat must satisfy the gates. A sample failure stops that measurement. Raw probe records stay in the run directory. Do not run unreviewed code on a lab runner. Plan for flash endurance and use a controller that reuses verified images across samples.

Current in microamps is distinct from power and energy. For power or energy, instrument the supply and declare limits on metrics returned by your controller, for example `power_uw` or `energy_uj`. The included simulated adapter and PTY tests exercise the protocol, with no physical measurements.
