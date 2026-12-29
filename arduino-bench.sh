#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Called from benchmark.sh in a new, disposable Git working directory.
set -euo pipefail
fetch_tree() {
  local path=$1 repo=$2 rev=$3
  git init -q "$path"
  git -C "$path" fetch -q --depth 1 "https://github.com/$repo.git" "$rev"
  local hash
  hash=$(git -C "$path" rev-parse 'FETCH_HEAD^{commit}')
  test "$rev" = "$hash"
  echo "$repo $hash" | tee -a "$destination/sources.txt"
  git -C "$path" archive "$hash" | tar xf - -C "$path"
  rm -rf "$path/.git"
}
fetch_tree core arduino/ArduinoCore-avr 42fa4a1ea1b1b11d1cc0a60298e529d37f9d14bd
if [[ $1 == isp ]];then
  fetch_tree examples arduino/arduino-examples 50b66a3ce1e4e5e69cd96d3af5ca41a3383b311a
  sketch=$(find examples -name ArduinoISP.ino -print -quit)
else
  fetch_tree firmata firmata/arduino c285135275c4dd4f0d0bbf82da3c5844a29eaf07
  fetch_tree servo arduino-libraries/Servo 8297c322120d9eb21478eb48f1f3d80219b9d800
  sketch=firmata/examples/StandardFirmata/StandardFirmata.ino
fi
test -s "$sketch"
{
  echo '#include <Arduino.h>'
  if [[ $1 == firmata ]];then echo '#include <Firmata.h>';fi
  # Forward declarations normally inserted by the Arduino sketch preprocessor.
  sed -nE '/^(void|int|float|boolean|bool|byte|char|uint8_t|unsigned long|unsigned int|unsigned char|uint16_t) [A-Za-z_][A-Za-z0-9_]*\([^\)]*\)[[:space:]]*(\{|$)/{s/\).*/);/;p;}' "$sketch"
  cat "$sketch"
} > sketch.cpp
cp "$root/arduino.mk" Makefile
git add -f Makefile sketch.cpp core
if [[ $1 == firmata ]];then git add -f firmata servo; fi
GIT_AUTHOR_DATE=2025-01-01T00:00:00Z GIT_COMMITTER_DATE=2025-01-01T00:00:00Z git -c user.name=fixture -c user.email=fixture@example.invalid commit -qm 'AVR benchmark assembly'
