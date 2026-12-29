# Field guide

For the recovery preview, read [RECOVERY.md](RECOVERY.md) and [BENCHMARKS.md](BENCHMARKS.md).

## First run

| Command | What happens |
|---|---|
| `snipfit demo` | Build and test the embedded fixture in a disposable Git repository. Use `make demo` in the source checkout to keep reports. |
| `snipfit` | Preview `snipfit.fit` in the current directory if present, otherwise search here for a single ELF. |
| `snipfit build/` | Inspect one .elf, or list explicit choices if several exist. Search skips hidden directories and stops at depth six or 50,000 entries. |
| `snipfit a.elf b.elf` | Show changes from a to b. |
| `snipfit init` | Create a single-board profile using a built image. Existing profiles are preserved. |
| `snipfit fit` | Preview the default profile or the only .fit file in the directory. |
| `snipfit run` | Execute the trusted profile on snapshots of the current commit. Use `snipfit run release.fit` to select another. |

Run setup at the repository root. Check the suggested origins against your linker script. Supply actual product budgets, a clean build command that produces the same ELF path, and a test command. Choose tracked files and a unique single-line string for each allowed substitution. Give related edits the same group name. Press Enter at the file prompt to finish. Commit any tracked changes before executing. Untracked sources and build outputs are absent from the snapshots.

## Fast inspection

Use `snipfit --help` for the command list. Numbers accept decimal bytes, 0x hex, KiB and MiB. The reader accepts little-endian ET_EXEC, static ELF32 and ELF64. Each input must be a regular file up to 256 MiB.

- `inspect` merges ranges covered by PT_LOAD segments. Flash counts file-backed bytes at physical load addresses. RAM includes writable mappings, copied segments at their virtual addresses and zero-fill tails. Occupied bytes exclude gaps. Span includes gaps from the first address. A writable executable mapping is flagged as ambiguous.
- `check ELF FLASH_ORIGIN FLASH_LIMIT RAM_ORIGIN RAM_LIMIT --json` checks high-water spans starting at the specified origins. Use the application origin, including any intentional offset. A segment below an origin is an input error. Use `--text` for the terminal.
- `diff OLD NEW` compares occupied bytes on the same architecture. Symbols are grouped by exact name. Duplicate names, aliases and folded functions make attribution approximate. Refer to segment totals for budgets.
- `why MAP SYMBOL` looks for GNU archive extraction evidence and exact cross references. Supply the linker spelling, including C++ mangling. Some references can be discarded by section collection. A map alone cannot prove savings.
- `history history.txt 512KiB` reads chronological lines of revision and byte count separated by whitespace. It prints the first observation and every crossing, including later recoveries. It does not check out or run prior commits.

## Profile grammar

One directive per line. Blank lines and whole lines starting with # are ignored. Use ASCII relative paths with letters, digits, periods, underscores, slashes and hyphens. Avoid symlinks. The example accepts three edits in two logical groups.

```text
board mini 0x08000000 512 0x20000000 512
board plus 0x08000000 2048 0x20000000 128
elf demo.elf
image demo.bin 2048
require packet
require record
timeout 30
build sh build.sh
test g++ -std=c++17 -Os vectors.cpp demo.cpp lookup.cpp -o vectors && ./vectors
change checksum demo.cpp | #define PACKET_TINY 0 | #define PACKET_TINY 1
change checksum demo.cpp | #define RECORD_TINY 0 | #define RECORD_TINY 1
change queue demo.cpp | #define SMALL_QUEUE 0 | #define SMALL_QUEUE 1
```

- Each board has a unique name, flash origin, flash capacity, RAM origin and RAM capacity. Up to 64 boards. They share the build and test commands. Select flags and device variants with the environment variable `SNIP_BOARD`.
- Choose an untracked ELF output. Optional `image` checks the byte size of an additional packaged artifact. Supply a final .bin or actual upload image, never a text representation of a binary budget.
- Optional repeated `require` lines name defined allocated symbols. Use an unstripped ELF for these checks. Validate capabilities and resolved Kconfig values in your test command too. A symbol name alone cannot prove behavior.
- One build and one test command are required. Both run under `sh -ec` with an independent GNU timeout (default 120 seconds, maximum 7,200). Return nonzero when tests fail. Do not replace the ELF or package during testing. Large build logic belongs in tracked scripts.
- Declare up to 16 changes. The first field after `change` is the shared group name. FROM must match exactly once. The two strings are trimmed literal substrings. Choose distinct, non-overlapping replacements and avoid pipes in FROM. Numbering begins at bit value 1, then 2, 4, 8 and so on. Combined masks add the values.
- Keep essential checks locked by omitting their switches and asserting the required behavior. Changing compiler flags, diagnostics, memory limits or queue size can affect runtime behavior. Review the patch and measure those trade-offs on hardware.

## Execution and evidence

Run in the Git root with tracked changes committed. Only Git HEAD is archived. Untracked files, submodule contents, Git metadata and generated SDK dependencies are absent from each clean trial. Arrange external toolchains through your runner environment. Keep build output paths untracked. A profile can live outside the repository. It is copied to the results directory, so keep credentials out of it.

`--max-trials` includes the baseline and counts configurations, not boards. The default cap is 12, and one additional clean confirmation is reserved. With two boards this means at most 26 builds. The search stops immediately if the baseline passes. Add `--recover 5KiB` to require savings against each measurable baseline. After an actual failed link, use absolute board limits instead. Never enlarge the production linker region to declare success.

| Method | Order |
|---|---|
| group (default) | Baseline, whole multi-edit groups, singles, combinations of whole groups, other subsets |
| single | Baseline and independent changes only |
| exhaustive | Subsets by increasing edit count, still subject to the cap |

All modes choose fewer edits first, then lower combined flash span. The first exact tie wins. Confirmation compares the measured spans, package sizes and pass statuses on a clean repeat. It does not prove bit-for-bit identity. Inspect the trial log for the actual tests. A candidate is never installed automatically.

### Integration limits

The CMake and Zephyr profiles are templates. The Zephyr project must have a configured west environment, the chosen board, the named setting and its own verification script. An SDK requiring a parent workspace may need a runner-specific wrapper. For multiple disjoint banks, separate bootloader and application images or dynamic memory budgets, add explicit checks in the project test. The core reports only one pair of spans per board.

### Exit codes

| Code | Meaning |
|---|---|
| 0 | Success, including preview or a confirmed fit |
| 1 | No fitting choice among completed trials, budget exceeded or last historical point over limit |
| 2 | Partial artifact analysis or no map evidence |
| 3 | Invalid inputs, failed infrastructure, unstable confirmation or incomplete search due to errors without a fit |

Check the JSON status and examined count. A capped search with no solution cannot prove impossibility. Log output can contain sensitive project information. Keep reports inside your approved CI boundary.
