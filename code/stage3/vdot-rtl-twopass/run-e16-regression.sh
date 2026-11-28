#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"
work=$(mktemp -d)
echo "Build and simulation logs: $work"
python3 -m zipfile -e ../../stage2/K07_TEAM_HANDOFF_20261106_v2.zip "$work"
if ! verilator --binary --timing --assert -j 4 -Wno-fatal \
    --Mdir "$work/build" --top-module e16_regression \
    e16-regression.sv VDotFu_generated.sv "$work/01_K07/rtl/K07.sv" \
    >"$work/build.log" 2>&1; then
  tail -40 "$work/build.log"
  exit 1
fi
"$work/build/Ve16_regression" | tee "$work/regression.log"
ulimit -c 0
if "$work/build/Ve16_regression" +force_collision >"$work/collision.log" 2>&1; then
  echo "Expected the RTL assertion to stop the forced collision run"
  exit 1
fi
grep -F "e16 pass-2 request slot collides" "$work/collision.log"
