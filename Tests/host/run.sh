#!/bin/bash
# Host test of the PanelMCU logic(Tests/host/panel_logic.c): builds a fresh
# binary from App/ with the hardware layer left out, C11, ASan + UBSan,
# warnings as errors, and runs it. Usage(Linux/WSL): Tests/host/run.sh
set -eu
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/host-tests"
rm -rf "$OUT" && mkdir -p "$OUT"
${CC:-gcc} -std=c11 -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all \
  -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror -I "$ROOT/App" \
  "$ROOT/App/config.c" "$ROOT/App/inputs.c" "$ROOT/App/link.c" "$ROOT/App/sim.c" \
  "$ROOT/Tests/host/panel_logic.c" -o "$OUT/panel_logic"
"$OUT/panel_logic"
