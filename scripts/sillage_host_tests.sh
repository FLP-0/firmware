#!/bin/sh
# Build and run the Sillage tests that need no Flipper, with sanitizers on.
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

cc -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    "$ROOT/lib/subghz/rf_policy/rf_policy.c" \
    "$ROOT/lib/subghz/rf_policy/tests/test_rf_policy.c" \
    -o "$OUT/test_rf_policy"

"$OUT/test_rf_policy"
