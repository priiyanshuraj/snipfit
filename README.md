# Snipfit

**Find a patch that fits your firmware into flash and RAM.**

[![Firmware fit](https://github.com/priiyanshuraj/snipfit/actions/workflows/ci.yml/badge.svg)](https://github.com/priiyanshuraj/snipfit/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-Apache%202.0-blue)](LICENSE)
[3D walkthrough](https://snipfit-cli.vercel.app) · [Product plan](PRD.md) · [Profile reference](GUIDE.md) · [Tests](test.sh)

In the bundled Mini example, two functions use the same lookup table. Change either one to a smaller implementation and the firmware **grows by 64 bytes**. Change both and the linker can finally throw out the table.

Snipfit tries those combinations in temporary copies of your Git commit. It checks each board's budgets, runs your tests on fitting images and rebuilds the best candidate from scratch. You get a patch and a record of every attempt. Your branch stays untouched.

## Enforce firmware budgets on every PR

**New in 1.6.0-dev.** Add Snipfit to your existing CI build job. Capture the base firmware and compare the candidate, with configurable image and writable footprint budgets.

```yaml
- uses: priiyanshuraj/snipfit@main
  with:
    mode: snapshot
    root: build
# Build the PR revision with your existing SDK/toolchain.
- uses: priiyanshuraj/snipfit@main
  with:
    root: build
    max-growth: '512'
```

Native artifact adapters support **Zephyr, ESP-IDF, PlatformIO and STM32Cube**. Snipfit detects supported build outputs, compares targets, enforces limits and writes a GitHub check summary plus JSON. ESP-IDF also checks compiled app partition capacity. Optional strict recovery uses an explicitly configured trusted profile. The v2 snapshot includes symbol/section attribution, physical address-range policies, and an offline per-revision timeline. Native recovery evaluates approved build or source variants, repeats the test oracle and checks a clean rebuild before offering a patch.

[Enterprise governance and native recovery](ENTERPRISE.md) · [Complete CI setup and native build recipes](PR-CI.md) · [Native workflow](.github/workflows/native.yml)

## Can you recover 10% without changing the tested behavior?

Build the development version from source with `make`. In your firmware repository, use a [board profile](TUNING.md) with the compiler, memory limits, a deterministic test program (`oracle`) and the image you flash.

```sh
snipfit recover 10% --method guided --strict --max-trials 36
```

Snipfit measures compiler flags, tries combinations around the smallest successful builds and rejects output differences or static RAM growth. It produces a reviewable patch only when every board reaches the target and the winner passes a clean rebuild. With an `image` entry, the rebuilt image must have the same SHA-256 as the winner.

**One of five upstream builds cleared 10%.** For this comparison we asked for at least one byte back, so smaller improvements are visible too. Each target ran 36 configurations plus a clean confirmation. No firmware features were disabled.

| Firmware | Original flash | Selected flash | Saved | Static RAM before → after |
|---|---:|---:|---:|---:|
| Klipper | 33,160 B | 29,380 B | **3,780 B (11.40%)** | 408 → 408 B |
| ArduinoISP | 4,848 B | 4,580 B | 268 B (5.53%) | 493 → 493 B |
| Grbl | 29,738 B | 28,430 B | 1,308 B (4.40%) | 1,633 → 1,633 B |
| MicroPython minimal | 66,416 B | 63,812 B | 2,604 B (3.92%) | 2,504 → 2,500 B |
| StandardFirmata | 13,484 B | 13,010 B | 474 B (3.52%) | 1,016 → 1,016 B |

[Verified run](https://github.com/priiyanshuraj/snipfit/actions/runs/52479856314) · [Reproduction and test coverage](BENCHMARKS.md#guided-search-on-five-firmware-builds) · [Check a physical fixture](RECOVERY.md#compare-timing-current-and-stack-against-the-same-board)

Klipper started at `-O2` with LTO. The same winning build saved 5.26% versus the `-Os` trial. The Arduino sketches use a pinned Uno benchmark harness. These results cover specific emulated exchanges and workloads. Verify timing, power and hardware behavior on your own boards.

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

[Follow the 3D walkthrough and see all five firmware benchmarks](https://snipfit-cli.vercel.app/). The site shows [five measured builds](https://github.com/priiyanshuraj/snipfit/actions/runs/52481122653) alongside [Cortex-M4 cross-build measurements](https://github.com/priiyanshuraj/snipfit/actions/runs/52460257529). The local demo compiles two x86 targets, so the byte counts differ.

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
