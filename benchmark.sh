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
build make -j2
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
build make olddefconfig PYTHON=python3 && grep -qx CONFIG_MACH_atmega2560=y .config && make -j2 V=1 PYTHON=python3
require main
oracle avr-objcopy -O binary -j .text -j .data out/klipper.elf klipper.bin && node "$EMULATOR" klipper.bin || { avr-objdump -d out/klipper.elf | grep -E '^[ ]*68:|<__vector_26>:|0x00[Cc]6' | head -6 >&2; exit 1; }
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
build make -j2
require main
oracle "$EMULATOR" app.elf "$SKETCH" || { avr-nm -n app.elf | awk '$1>="00000e00" && $1<="00001500"' | tail -8 >&2;exit 1; }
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
grep -E 'CROSS|OPT|CFLAGS|LDFLAGS|COMPILE|\.elf|CONFIG|defconfig|^LD ' "$(awk '/^tune /{print $2}' ../target.fit)" | head -80
if [[ $1 == micropython ]]; then
  sed -n '/void Reset_Handler(void) {/,/^}/p' ports/minimal/main.c | head -60
  grep -E 'isr_vector|Reset_Handler|main\(|vector_table|reset_handler' ports/minimal/main.c || true
  grep -E '^[a-z].* (mp_binary_op|mp_execute_bytecode|mp_lexer_to_next|mp_parse)\(' py/{runtime,vm,lexer,parse}.c || true
  grep -E 'USART|UART|0x|CROSS|stdin|stdout' ports/minimal/uart_core.c || true;fi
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
  tail -20 "$dir/$(jq -r '.results[0].log' "$dir/report.json")" | cut -c1-200
  if test -s "$dir/fit.patch"; then
    git apply --check "$dir/fit.patch"
    cp "$dir/fit.patch" "$destination/"
    cat "$dir/fit.patch"
  fi
  jq '.confirmed[] | {board,flash_saved,ram_saved,percent:(100*.flash_saved/(.flash+.flash_saved)),reached_ten_percent:(10*.flash_saved>=.flash+.flash_saved)}' "$dir/report.json" | tee "$destination/savings.json"
  jq -e '.strict and .results[0].flash > 0 and .results[0].behavior=="reference" and .examined>1 and any(.results[];.behavior=="matched") and (.status=="NO_FIT_FOUND" or (.status=="FIT" and .results[-1].confirm and .results[-1].behavior=="matched"))' "$dir/report.json" >/dev/null || status=3
  while read -r log;do
    echo "$log";grep -E "error:|undefined reference|Error:|UART0|mismatch|Invalid|invalid" "$dir/$log" | head -14 | cut -c1-300 || true; tail -14 "$dir/$log" | cut -c1-250
  done < <(jq -r '.results[]|select(.status!="PASS" and .status!="RECOVERY")|.log' "$dir/report.json" | head -3)
fi
if [[ $status -gt 1 ]];then exit "$status";fi
test -s "$dir/report.json"
