#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Synthetic values for contract tests. Does not communicate with a device.
set -eu
digest=$(sha256sum "$SNIP_ELF" | cut -d' ' -f1)
test "$digest" = "$SNIP_SHA256"
printf 'nonce %s\nboard %s\nsha256 %s\ndevice SIM-%s\n' "$SNIP_NONCE" "$SNIP_BOARD" "$digest" "$SNIP_BOARD"
printf 'latency_us 375\ncurrent_ua 1800\nstack_bytes 384\n'
