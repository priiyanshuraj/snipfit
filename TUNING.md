# Tune a firmware build with Snipfit

Use a clean Git checkout on Linux. Run only trusted profiles and projects in an isolated environment. Build, test and oracle commands have your permissions. Never give a simulator job flashing credentials.

## Two commands after setup

Build this checkout with `make`. Put the following in your firmware repository as `snipfit.fit`, changing the paths, addresses, test and emulator commands for your target. Commit the firmware and build files. The profile itself can live outside the Git snapshot.

```text
board m4 0x08000000 1MiB 0x20000000 128KiB
elf build/app.elf
build make -j2
tune Makefile arm-none-eabi-gcc CFLAGS LDFLAGS
function src/filter.c filter_update
require main
oracle ./run-vectors build/app.elf
test ./regression-tests build/app.elf
```

```sh
snipfit discover
snipfit recover 512 --smallest --max-trials 16
```

The preview shows the chosen driver and commands without executing them. Recovery establishes a baseline, searches up to 16 configurations including that baseline, and repeats the winner in a fresh directory. The goal is 512 bytes per board. `--smallest` minimizes summed flash span among passing trials and breaks ties with edit count. Omit it to prioritize fewer edits. A cap limits evidence to the configurations tried. Confirmation is one extra build.

## How the search works

1. `tune MAKEFILE DRIVER COMPILE_VARIABLE LINK_VARIABLE` opts into GNU Make tuning. Use this instead of `scan` and `change`. The variables must be used in the active recipes. If both stages use `COMPILE`, name it twice. Snipfit inserts temporary PATH shims around the named GCC driver and corresponding GNU ld. It captures arguments separately for parallel calls and reports relevant flag counts. Temporary argv files disappear after the run.
2. Baseline flags guide trials of section splitting, garbage collection, size settings, GCC inlining and loop passes, AVR prologue sharing and relaxation, and compile/link LTO. A direct ld build needs an explicit `gcc-link` line giving the complete, reviewed replacement for the link flags. It switches the Make variable LD to the GCC driver for that trial. Keep ABI flags, startup policy, memory script and required libraries consistent. See [the exact profiles](benchmark.sh). Optional `native-object build/main.o` appends a target-specific `-fno-lto` exception to the LTO recipe. Use the path relative to Make’s working directory. This keeps startup data such as a vector table in a native object when whole-program analysis could discard it. Verify the boot image separately.
3. Optional `function FILE.c NAME` entries (up to four) allow a local GCC optimize attribute for size and reduced inlining. Only a single simple, unindented C definition with the opening brace on the signature line and a sized symbol on every baseline qualifies. Review the generated source diff. This is a conservative text matcher and cannot resolve macros, conditional source paths or identical local names.
4. Optional `oracle COMMAND` must run deterministic checks and emit 1 byte to 1 MiB of meaningful output. Its stdout must match the original per board byte for byte. It runs even before the size gate on measured candidates. Put diagnostics on stderr. A nonzero exit, empty output or oversized transcript is an error. The required `test` still runs on qualifying builds. A lab profile additionally requires `--hardware`.
5. Read `summary.md` and `report.json` in the printed directory. Look for the compiler counts, skipped recipes, per-trial reasons, oracle verdicts, largest baseline symbols and largest symbol deltas. Deltas are candidate minus baseline. Aliases can overlap, symbols can disappear through inlining and padding still counts toward flash span. A confirmed change produces `fit.patch`. Inspect it, run `git apply --check`, and repeat your normal target tests before merging.

## Diagnosing a miss

| Result | Next check |
|---|---|
| TRACE_INCOMPLETE | Make must find the named compiler and linker via PATH. Use a clean build with explicit source, object and output arguments. |
| INEFFECTIVE_FLAGS | Inspect variable expansion, overrides and the last optimization level. The expected flag did not reach additional invocations. |
| RECOVERY | Compare the measured span with the target. A smaller symbol can be offset by alignment or growth elsewhere. |
| ORACLE_ERROR | Check the emulator exit code, timeout, output size and log. A reference failure stops the search. |
| BEHAVIOR_CHANGED | Compare the two .stdout files. Reject the patch until the difference is understood. |
| BUILD_ERROR / MISSING_SYMBOL | Check supported flags, linker script, required entry points and LTO visibility. |
| UNSTABLE | The clean confirmation disagreed with the selected result. No patch is emitted. |

**Scope.** Designed for a single firmware link per board. Absolute tool paths, wrappers that replace PATH, response files, secondary tools and multi-image builds can hide or mix calls. The trace shows driver arguments, not individual optimizer decisions. Use the existing explicit-change profiles for other build systems. Compiler settings can change performance, stack use, timing and diagnostics. Equivalent transcripts only cover the exercised cases. Logs and oracle outputs may contain private project data. Review them before sharing.

## Set a percentage target and search combinations

Build the development CLI from source. Use an existing trusted profile with `tune`, a deterministic `oracle` and your normal regression `test`.

```sh
snipfit recover 10% --method guided --strict --max-trials 36
```

The target is a whole percentage from 1 to 100. Snipfit rounds the required saving **up** to the nearest byte on each board. A 10% request against 33,162 bytes needs at least 3,317 bytes back. For an exploratory run, replace `10%` with `1` to record the smallest passing image even if the savings fall below 10%. When no trial qualifies, the run emits a report without a patch.

Guided search starts with a combination suited to the target, measures individual flags, combines useful changes, then adds or removes one change at a time around the smallest viable builds. It ranks by total flash, breaking ties by fewer edits. It avoids combining competing size levels. There are up to 16 edit bits. The trial budget includes baseline and excludes a clean confirmation. No optimality guarantee applies.

### What strict mode checks

- Run the baseline oracle twice against the same ELF. Reject unstable or empty results.
- Compare each measured candidate's stdout byte for byte against that board's reference. Reject static RAM growth even when the board has headroom.
- Run the configured tests on fitting candidates. Rebuild the winner from a fresh snapshot and rerun its checks.
- With `image PATH LIMIT`, compare SHA-256 of the packaged bytes between the winning build and its repeat. Without `image`, there is no package identity check. Compiler timestamps or embedded build IDs can legitimately cause a difference. Stabilize these inputs before interpreting a failure.

A matching transcript is evidence for those inputs only. Supply meaningful edge cases, error paths and timing checks. A constant string or a host program that never exercises the ELF can give false confidence. Keep expected results independent of the candidate. Test real boards separately.

### New report fields

`recover_percent` is zero for byte goals. `confirmed[].target_bytes` is the per-board minimum saving. `strict` identifies strict runs. `results[].image_sha256` identifies the declared image when strict hashing is enabled. Look for `UNSTABLE_REFERENCE`, `BEHAVIOR_CHANGED`, `RAM_GROWTH` and `UNSTABLE`. A failing build or rejected trial cannot win. Published savings describe the winning configuration only.
