# Snipfit

**Find a patch that fits your firmware into flash and RAM.**

[![Firmware fit](https://github.com/priiyanshuraj/snipfit/actions/workflows/ci.yml/badge.svg)](https://github.com/priiyanshuraj/snipfit/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-Apache%202.0-blue)](LICENSE)
[3D walkthrough](https://snipfit-cli.vercel.app) · [Product plan](PRD.md) · [Profile reference](GUIDE.md) · [Tests](test.sh)

In the bundled Mini example, two functions use the same lookup table. Change either one to a smaller implementation and the firmware **grows by 64 bytes**. Change both and the linker can finally throw out the table.

Snipfit tries those combinations in temporary copies of your Git commit. It checks each board's budgets, runs your tests on fitting images and rebuilds the best candidate from scratch. You get a patch and a record of every attempt. Your branch stays untouched.

## On main · tune already optimized firmware

Give Snipfit the Makefile, compiler and flag variables in your board profile. Add a deterministic program that runs the ELF and prints the behavior you care about. [See a complete profile](TUNING.md).

```text
tune Makefile arm-none-eabi-gcc CFLAGS LDFLAGS
oracle ./run-vectors build/app.elf
```

```sh
make  # Build the development CLI in the Snipfit checkout
# From your firmware repository with snipfit on PATH
snipfit recover 512 --smallest --max-trials 16
```

The CLI records real compiler arguments, skips settings already in effect and tries GCC LTO, size flags and selected C functions. Compare symbol sizes and rejected trials in the report. When you configure an oracle, a smaller image with different output is rejected. A winner must repeat on a fresh build.

| Project | Baseline flash | Selected flash | Flash saved | Static RAM before → after |
|---|---:|---:|---:|---:|
| MicroPython minimal | 66,416 B | 64,556 B | **1,860 B (2.80%)** | 2,504 → 2,500 B |
| Grbl | 29,738 B | 28,624 B | **1,114 B (3.75%)** | 1,633 → 1,633 B |
| Klipper | 33,162 B | 30,214 B | **2,948 B (8.89%)** | 408 → 408 B |

[GitHub Actions run 52473792537](https://github.com/priiyanshuraj/snipfit/actions/runs/52473792537) at [6a54d59](https://github.com/priiyanshuraj/snipfit/commit/6a54d5961007dbd6787078d7f4e7e7170697c675) tested 16 configurations per project and repeated each winner. Checks covered MicroPython REPL arithmetic, the Grbl startup banner and Klipper’s queued startup frame. These are emulator checks. [Read the test limits and reproduce the results](BENCHMARKS.md#traced-gcc-experiments-on-optimized-upstream-builds).

## Previous preview 1.2.0-rc.1 · find candidate edits automatically

```sh
curl -fsSL https://snipfit-cli.vercel.app/preview.sh | sh
~/.local/bin/snipfit-rc discover
```

Run discovery from a clean Git root. It reads the commit and prints candidate compiler and build settings. No build scripts run during discovery. Create a board profile with `snipfit-rc init` once, or use an existing one.

```sh
snipfit-rc recover 32KiB --preview
snipfit-rc recover 32KiB
```

Recovery rebuilds a trusted project and runs the configured tests. A 32 KiB request means measured flash savings on every configured board. Nothing is pushed unless you explicitly pass `--draft-pr BASE`. Lab probes require both a configured adapter and `--hardware`. The preview installs alongside the stable binary.

[Discovery rules and lab protocol](RECOVERY.md) · [Reproduce the benchmarks](BENCHMARKS.md)

The previous preview uses static discovery. Build from source for traced tuning, `oracle` and `--smallest`.

For the source archive, run `git init && git add . && git -c user.name=local -c user.email=local@example.invalid commit -m baseline` in a freshly extracted directory, then `make && ./snipfit recover 512 auto.fit`. This example finds two existing compact implementations from source. Profiles use the clean Git commit, never uncommitted edits.

## Try the stable version in two commands

Install the [Linux x86-64 binary](https://github.com/priiyanshuraj/snipfit/releases/tag/v1.1.0) and run the bundled example from any directory.

```sh
curl -fsSL https://snipfit-cli.vercel.app/install.sh | sh
~/.local/bin/snipfit demo
```

The [installer](install.sh) verifies the pinned SHA-256 and installs to `~/.local/bin` without sudo. Add that folder to PATH with `export PATH="$HOME/.local/bin:$PATH"` if needed. The demo uses Git, GNU g++, binutils, diffutils, tar and coreutils in a temporary directory. No hardware or Python required.

**Already have a build?** Run `snipfit build/` to inspect it or `snipfit old.elf new.elf` to compare two images. Neither runs project scripts.

**Want a patch?** Run `snipfit init` at your Git root. Confirm the memory limits, build and test commands and allowed edits. Review the generated profile with `snipfit fit`. Use `snipfit run` to rebuild and test in a trusted project. Review the resulting patch before applying it.

[Scroll through all eight builds in 3D](https://snipfit-cli.vercel.app/). The site replays [Cortex-M4 cross-build measurements](https://github.com/priiyanshuraj/snipfit/actions/runs/52460257529). The local demo compiles two x86 targets, so the byte counts differ.

## Build the experiment from source

Linux x86-64 with Git, Make, GCC/G++ 12+ and GNU binutils. No account, device, Python runtime or model download.

```sh
git clone https://github.com/priiyanshuraj/snipfit.git && cd snipfit
make demo
```

The example builds real freestanding i386 and x86-64 modules with simulated board budgets. These are reference results on GCC 14.2.0. Compiler versions can change the numbers.

| Trial | Mini flash / 512 B | Plus RAM / 128 B | Decision |
|---|---:|---:|---|
| Current build | 1,092 B | 288 B | Both exceed limits |
| Change either CRC caller | 1,156 B | 288 B | Worse |
| Change both callers | 93 B | 288 B | Plus still fails |
| Shrink queue alone | 1,092 B | 96 B | Mini still fails |
| Both callers + smaller queue | **93 B** | **96 B** | **Both pass** |

The selected image uses 68 B of flash on Plus. The host harness checks each checksum function on 1,026 inputs. Queue throughput, deadlines, stack and energy still need review. The fixture illustrates a trade-off, not a recommendation to shrink production queues.

## Bring your own build

Install a single C++20 executable with `make install PREFIX="$HOME/.local"`. These commands inspect artifacts without running project scripts.

```sh
snipfit inspect build/firmware.elf
snipfit diff previous.elf build/firmware.elf
snipfit why build/firmware.map printf
snipfit check build/firmware.elf 0x08000000 256KiB 0x20000000 64KiB --json
```

Generate a GNU linker map with `-Wl,-Map=firmware.map,--cref`. Even when the link fails, a partial map may show what pulled in an archive member.

### Search a trusted project

Start with [CMake.fit](CMake.fit), [zephyr.fit](zephyr.fit) or the working [demo.fit](demo.fit). Edit the board limits, paths, tests and permissible alternatives. Only named text replacements can be proposed. Snipfit does not invent new implementations.

```sh
snipfit fit release.fit
snipfit fit release.fit --run --max-trials 12
```

The first command previews the commands and edit groups. The second runs shell commands from your profile against tracked Git HEAD. Run only in a trusted repository, on a clean, low-privilege runner. Temporary copies isolate ordinary build outputs, **not arbitrary commands**.

Every run prints a fresh directory under `.snipfit/`.

| File | How to use it |
|---|---|
| `summary.md` | Compare each board or append to a CI job summary |
| `report.json` | Automate decisions using status, selected mask and per-trial results |
| `fit.patch` | Inspect with `git apply --stat` and `git apply --check` before applying |
| `profile.txt` and logs | Review exact inputs, failures and test output locally |

## Verification

```sh
make test
./snipfit fit cortex.fit --run
```

Tests require Bash and jq. The last command also needs GNU Arm Embedded with arm-none-eabi-g++. It cross-links Cortex-M4 code and runs host checksum tests. It does not run the device code on silicon. [CI](.github/workflows/ci.yml) runs both checks.

## Where it works

Start with statically linked, little-endian ELF32/ELF64 images with one contiguous flash and one contiguous RAM region. The inspector uses load segments, not the size of the ELF on disk. Complex overlays, compressed boot images, split banks and runtime RAM peaks require extra checks. A passing build is evidence for the configured limits and tests only.

Read [GUIDE.md](GUIDE.md) for selection rules, failure handling and integration boundaries. See [PRD.md](PRD.md) for the research, design decisions and enterprise pilot criteria.

Apache License 2.0 · Contributions and reproducible failing fixtures welcome.
