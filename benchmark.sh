#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Only use trusted upstreams on disposable runners. No device or network I/O by the emulators.
set -euo pipefail
export LC_ALL=C
root=$PWD
bin=$(realpath ./snipfit)
destination=$(realpath -m "${BENCH_OUT:-.snipfit/bench}/${1:?choose grbl, micropython, klipper, isp or firmata}")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$destination"
cd "$work"
export EMULATOR="$work/check"
case $1 in
grbl)
  repo=gnea/grbl
  rev=40eb439bf2afc4c6f3003836c396e183ba72c45b
  tool=avr
  cat > target.fit <<'PROFILE'
board atmega328p 0 32768 0x800100 2048
elf build/main.elf
tune Makefile avr-gcc COMPILE COMPILE
function grbl/gcode.c gc_execute_line
build make -j2 && avr-objcopy -O binary -j .text -j .data build/main.elf flash.bin
image flash.bin 32KiB
require main
oracle "$EMULATOR" build/main.elf grbl
test avr-size build/main.elf && test -s grbl.hex && avr-objdump -h build/main.elf | grep -q .text
PROFILE
  ;;
micropython)
  repo=micropython/micropython
  rev=ecfdd5d6f9be971852003c2049600dc7b3e2a838
  tool=arm-none-eabi
  cat > target.fit <<'PROFILE'
board minimal 0x08000000 1MiB 0x20000000 128KiB
elf ports/minimal/build/firmware.elf
tune ports/minimal/Makefile arm-none-eabi-gcc CFLAGS LDFLAGS
native-object build/main.o
gcc-link $(CFLAGS_CORTEX_M4) -nostdlib -T stm32f405.ld -Wl,-Map=$@.map,--cref,--gc-sections,--build-id=none,-u,main
function py/runtime.c mp_binary_op
function py/vm.c mp_execute_bytecode
function py/lexer.c mp_lexer_to_next
function py/parse.c mp_parse
build make -C ports/minimal -j2 CROSS=1 V=1
image ports/minimal/build/firmware.bin 1MiB
require main
oracle "$EMULATOR" ports/minimal/build/firmware.elf
test arm-none-eabi-size ports/minimal/build/firmware.elf && arm-none-eabi-objdump -h ports/minimal/build/firmware.elf | grep -q .text
PROFILE
  ;;
klipper)
  repo=Klipper3d/klipper
  rev=0d67d9c45d2dc39f8b4be7d1bb54b94b2698a2b6
  tool=avr
  cat > target.fit <<'PROFILE'
board atmega2560 0 256KiB 0x800200 8KiB
elf out/klipper.elf
tune Makefile avr-gcc CFLAGS CFLAGS_klipper.elf
build make olddefconfig PYTHON=python3 && grep -qx CONFIG_MACH_atmega2560=y .config && TZ=UTC FAKETIME_DONT_FAKE_MONOTONIC=1 make -j2 V=1 PYTHON='faketime -f "2025-01-01 00:00:00" python3' && avr-objcopy -O binary -j .text -j .data out/klipper.elf flash.bin
image flash.bin 256KiB
require main
oracle node "$EMULATOR" flash.bin
test avr-size out/klipper.elf && test -s out/klipper.elf.hex
PROFILE
  ;;
isp|firmata)
  tool=avr
  export SKETCH="$1"
  cat > target.fit <<'PROFILE'
board uno 0 32256 0x800100 2048
elf app.elf
tune Makefile avr-gcc FLAGS FLAGS
build make -j2 && avr-objcopy -O binary -j .text -j .data app.elf flash.bin
image flash.bin 32256
require main
oracle "$EMULATOR" app.elf "$SKETCH"
test avr-size app.elf && avr-objdump -h app.elf | grep -q .text
PROFILE
  ;;
*) exit 2;;
esac
if [[ $1 == klipper ]];then
  export EMULATOR="$work/klipper-uart.cjs"
  cp "$root/klipper-uart.cjs" "$EMULATOR"
  npm install --prefix "$work" --no-audit --no-fund --ignore-scripts avr8js@0.21.0
elif [[ $tool == avr ]];then
  g++ -std=c++20 "$root/avr-uart.cpp" -o "$EMULATOR" -lsimavr -lelf
else
  g++ -std=c++20 "$root/arm-repl.cpp" -o "$EMULATOR" -lunicorn
fi
git init -q source
cd source
if [[ $1 == isp || $1 == firmata ]];then
  source "$root/arduino-bench.sh"
  repo=$1
  rev=$(git rev-parse HEAD)
else
  git fetch --quiet --depth 1 "https://github.com/$repo.git" "$rev"
  git checkout --quiet --detach FETCH_HEAD
  test "$(git rev-parse HEAD)" = "$rev"
fi
"$tool-gcc" --version | head -1 | tee "$destination/compiler.txt"
echo "$repo $(git rev-parse HEAD)"
"$bin" discover ../target.fit
start=$SECONDS
status=0
"$bin" recover 1 ../target.fit --method guided --strict --max-trials "${TRIALS:-36}" | tee "$work/log" || status=$?
dir=$(sed -n 's/^Report //p' "$work/log")
echo "Wall seconds: $((SECONDS-start))"
if test -f "$dir/report.json"; then
  cp "$dir"/{summary.md,report.json} "$destination/"
  cp ../target.fit "$destination/"
  for f in "$dir"/*.stdout;do if test -s "$f";then cp "$f" "$destination/";fi;done
  if test -n "${GITHUB_STEP_SUMMARY:-}"; then
    printf '## %s\n\n' "$repo" >> "$GITHUB_STEP_SUMMARY"
    cat "$dir/summary.md" >> "$GITHUB_STEP_SUMMARY"
  fi
  tail -10 "$dir/$(jq -r '.results[0].log' "$dir/report.json")" | cut -c1-200
  if test -s "$dir/fit.patch"; then
    git apply --check "$dir/fit.patch"
    cp "$dir/fit.patch" "$destination/"
    cat "$dir/fit.patch"
  fi
  jq '.confirmed[] | {board,flash_saved,ram_saved,percent:(100*.flash_saved/(.flash+.flash_saved)),reached_ten_percent:(10*.flash_saved>=.flash+.flash_saved)}' "$dir/report.json" | tee "$destination/savings.json"
  jq -e '.strict and .results[0].flash > 0 and .results[0].behavior=="reference" and .examined>1 and any(.results[];.behavior=="matched") and (.status=="NO_FIT_FOUND" or (.status=="FIT" and .results[-1].confirm and (.results[-1].image_sha256 | length)==64 and .results[-1].behavior=="matched"))' "$dir/report.json" >/dev/null || status=3
  while read -r log;do
    echo "$log";grep -E "error:|undefined reference|Error:|UART0|mismatch|Invalid|invalid" "$dir/$log" | head -14 | cut -c1-300 || true; tail -14 "$dir/$log" | cut -c1-250
  done < <(jq -r '.results[]|select(.status!="PASS" and .status!="RECOVERY")|.log' "$dir/report.json" | head -3)
fi
if [[ $status -gt 1 ]];then exit "$status";fi
test -s "$dir/report.json"

# Exercise the governance engine on the actual optimized upstream baseline and
# confirmed candidate. Builds are in this disposable checkout, never a user tree.
elf=$(sed -n 's/^elf //p' ../target.fit)
# Baseline and head must use the exact packaged image measured by recovery,
# not an incidental SDK .bin or ELF program-header padding.
read -r _ image _ < <(grep '^image ' ../target.fit)
snapshot_firmware() {
  local output=$1 packaged="${elf%.elf}.bin"
  if [[ "$image" != "$packaged" ]];then cp -- "$image" "$packaged";fi
  "$bin" pr snapshot "$elf" --regions "$destination/regions.txt" --out "$output"
}
build=$(sed -n 's/^build //p' ../target.fit)
read -r _ board fo fl ro rl < <(grep '^board ' ../target.fit)
export SNIP_BOARD="$board"
printf '* FLASH load %s %s 256MiB\n* RAM writable %s %s 256MiB\n' "$fo" "$fl" "$ro" "$rl" > "$destination/regions.txt"
mkdir -p "$destination/governance"
bash -ec "$build" > "$destination/governance/base-build.log" 2>&1
snapshot_firmware "$destination/governance/base.tsv"
"$bin" pr compare "$destination/governance/base.tsv" "$destination/governance/base.tsv" --json "$destination/governance/self.json"
jq -e '.status=="PASS" and .targets[0].symbol_detail and (.targets[0].regions|length)==4' "$destination/governance/self.json"
# Native profile recovery runs independent approved variants on already -Os/LTO
# Arduino sketches, using the same actual serial-protocol emulator as guided recovery.
if [[ $1 == isp || $1 == firmata ]];then
  cat > "$work/native.plan" <<'PLAN'
adapter elf
root app.elf
build make -j2
test avr-size app.elf
oracle "$EMULATOR" app.elf "$SKETCH"
variant prologues Makefile | FLAGS = -mmcu=atmega328p -Os -flto | FLAGS = -mmcu=atmega328p -Os -flto -mcall-prologues
variant inline Makefile | FLAGS = -mmcu=atmega328p -Os -flto | FLAGS = -mmcu=atmega328p -Os -flto -fno-inline-small-functions
variant loop Makefile | FLAGS = -mmcu=atmega328p -Os -flto | FLAGS = -mmcu=atmega328p -Os -flto -fno-tree-loop-optimize
goal 1
PLAN
  native_status=0
  "$bin" pr optimize "$work/native.plan" --out "$destination/native-recovery" --max-trials 3 || native_status=$?
  test "$native_status" -le 1
  jq -e '(.status=="FIT" or .status=="NO_FIT_FOUND") and (.trials|length)>=3 and any(.trials[];.measured)' "$destination/native-recovery/recovery.json"
  if test -s "$destination/native-recovery/fit.patch";then git apply --check "$destination/native-recovery/fit.patch";fi
fi
if test -s "$destination/fit.patch";then
  git apply "$destination/fit.patch"
  # Avoid stale Make objects across revisions.
  git clean -fdx -q -e .snipfit -e .config
  bash -ec "$build" > "$destination/governance/head-build.log" 2>&1
  snapshot_firmware "$destination/governance/head.tsv"
else
  cp "$destination/governance/base.tsv" "$destination/governance/head.tsv"
fi
gov="$destination/governance"
"$bin" pr compare "$gov/base.tsv" "$gov/head.tsv" --max-growth 256MiB --max-writable-growth 256MiB --json "$gov/report.json" --summary "$gov/summary.md"
jq -e '.status=="PASS" and .targets[0].symbol_detail and .targets[0].basis=="bin"' "$gov/report.json"
if test -s "$destination/fit.patch";then
  # Recovery requires byte-identical confirmation inside its isolated build.
  # An independent checkout may have path-dependent ELF/binary layout. Report
  # both measurements rather than asserting identical sizes across checkouts.
  jq --slurpfile fit "$dir/report.json" '
    {recovery_baseline: $fit[0].results[0].flash,
     recovery_candidate: ($fit[0].results[0].flash - $fit[0].confirmed[0].flash_saved),
     independent_baseline: .targets[0].before,
     independent_candidate: .targets[0].after,
     independent_savings: (.targets[0].before - .targets[0].after)}
  ' "$gov/report.json" | tee "$gov/rebuild-comparison.json"
  jq -e '.independent_savings > 0' "$gov/rebuild-comparison.json"
fi
"$bin" pr record "$gov/base.tsv" "$gov/history" baseline
"$bin" pr record "$gov/head.tsv" "$gov/history" candidate
"$bin" pr history "$gov/history" --out "$gov/history.html"
test -s "$gov/history.html"
if [[ -n "${GITHUB_STEP_SUMMARY:-}" ]];then cat "$gov/summary.md" >> "$GITHUB_STEP_SUMMARY";fi
