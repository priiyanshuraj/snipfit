#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Run on a clean Linux runner with the matching cross compiler. No device I/O.
set -euo pipefail
export LC_ALL=C
bin=$(realpath ./snipfit)
destination=$(realpath -m "${BENCH_OUT:-.snipfit/bench}/${1:?choose grbl or micropython}")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$destination"
cd "$work"
case $1 in
grbl)
  repo=gnea/grbl
  rev=40eb439bf2afc4c6f3003836c396e183ba72c45b
  tool=avr
  cat > target.fit <<'PROFILE'
board atmega328p 0 32768 0x800100 2048
elf build/main.elf
scan Makefile
build make -j2
require main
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
scan ports/minimal/Makefile
build make -C ports/minimal -j2 CROSS=1
require main
test arm-none-eabi-size ports/minimal/build/firmware.elf && arm-none-eabi-objdump -h ports/minimal/build/firmware.elf | grep -q .text
PROFILE
  ;;
*) exit 2;;
esac
git init -q source
cd source
git fetch --quiet --depth 1 "https://github.com/$repo.git" "$rev"
git checkout --quiet --detach FETCH_HEAD
test "$(git rev-parse HEAD)" = "$rev"
"$tool-gcc" --version | head -1 | tee "$destination/compiler.txt"
echo "$repo $rev"
grep -E 'CROSS|OPT|CFLAGS|COMPILE|\.elf' "$(awk '/^scan /{print $2}' ../target.fit)" | head -60
"$bin" discover ../target.fit
start=$SECONDS
status=0
"$bin" recover 1 ../target.fit --max-trials 12 | tee "$work/log" || status=$?
dir=$(sed -n 's/^Report //p' "$work/log")
echo "Wall seconds: $((SECONDS-start))"
if test -f "$dir/report.json"; then
  cp "$dir"/{summary.md,report.json} "$destination/"
  cp ../target.fit "$destination/"
  if test -n "${GITHUB_STEP_SUMMARY:-}"; then
    printf '## %s\n\n' "$repo" >> "$GITHUB_STEP_SUMMARY"
    cat "$dir/summary.md" >> "$GITHUB_STEP_SUMMARY"
  fi
  if test -s "$dir/fit.patch"; then
    git apply --check "$dir/fit.patch"
    cp "$dir/fit.patch" "$destination/"
  fi
  jq -e '.results[0].flash > 0 and .examined>1' "$dir/report.json" >/dev/null || status=3
fi
if [[ $status -gt 1 ]];then
  for f in "$dir"/*.log;do if test -f "$f";then tail -25 "$f";fi;done
  exit "$status"
fi
# A completed search with no improvement is a valid measurement.
test -s "$dir/report.json"
