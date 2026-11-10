#!/bin/sh
# Build and run the Sillage tests that need no Flipper, with sanitizers on.
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

# The firmware's own presets are built in, so that the tests see what the radio is given
cc -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$ROOT/lib/subghz/rf_policy/tests/host" -I"$ROOT/lib/drivers" \
    "$ROOT/lib/subghz/rf_policy/rf_policy.c" \
    "$ROOT/lib/subghz/devices/cc1101_configs.c" \
    "$ROOT/lib/subghz/rf_policy/tests/test_rf_policy.c" \
    -o "$OUT/test_rf_policy"

"$OUT/test_rf_policy"

cc -std=c11 -Wall -Wextra -Werror -pedantic -g \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$ROOT/applications/external/keeloq_rx_lab/core" \
    "$ROOT/applications/external/keeloq_rx_lab/core/hcs301_rx.c" \
    "$ROOT/scripts/tests/keeloq_rx_lab/test_hcs301_rx.c" \
    -o "$OUT/test_hcs301_rx"

"$OUT/test_hcs301_rx"

cc -std=c11 -Wall -Wextra -Werror -pedantic -g \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$ROOT/applications/services/desktop/helpers" \
    -I"$ROOT/applications/settings/dolphin_passport" \
    "$ROOT/scripts/tests/sillage/test_sillage_helpers.c" \
    -o "$OUT/test_sillage_helpers"

"$OUT/test_sillage_helpers"
