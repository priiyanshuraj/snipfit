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
  echo "$repo $hash" | tee -a "$destination/sources.txt"
  git -C "$path" archive "$hash" | tar xf - -C "$path"
  rm -rf "$path/.git"
}
fetch_tree core arduino/ArduinoCore-avr 1.8.6
if [[ $1 == isp ]];then
  fetch_tree examples arduino/arduino-examples HEAD
  sketch=$(find examples -name ArduinoISP.ino -print -quit)
else
  fetch_tree firmata firmata/arduino 2.5.9
  fetch_tree servo arduino-libraries/Servo 1.2.2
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
