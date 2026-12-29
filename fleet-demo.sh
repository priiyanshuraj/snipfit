#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
repo=$(cd "$(dirname "$0")" && pwd)
cli="$repo/snipfit"; out=$(realpath -m "${1:-$repo/fleet-demo.html}")
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
cp "$repo"/{demo.cpp,demo.ld,lookup.cpp,build.sh} .
sed -i 's/flags="\$target /flags="$target -fstack-usage /' build.sh
# Both image snapshots use the same fixture compiler, board and policy.
printf '* FLASH load 0x08000000 2048 0\n* SRAM runtime 0x20000000 4096 0\n* FLASH_RUNTIME runtime 0x08000000 2048 0\n' > memory.txt
for board in mini plus; do
  cp "$repo/demo.cpp" .
  for revision in baseline compact; do
    if [[ "$revision" = compact ]]; then
      sed -i 's/#define PACKET_TINY 0/#define PACKET_TINY 1/;s/#define RECORD_TINY 0/#define RECORD_TINY 1/' demo.cpp
    fi
    SNIP_BOARD="$board" sh build.sh
    "$cli" pr snapshot demo.elf --target "$board" --regions memory.txt --out image.tsv
    "$cli" stack . --frame-limit 256 --snapshot stack.tsv
    "$cli" pr record image.tsv "fleet/fixture-$board" "$revision" --stack stack.tsv
  done
done
"$cli" pr fleet fleet --out "$out"
sed -i 's/Firmware memory governance</Firmware memory governance · compiled fixture demo</;s/Recorded build artifacts. Compare boards and repositories without sending firmware to a service./Public sample using bundled x86 firmware fixtures. This is not a production fleet or physical board measurement./' "$out"
