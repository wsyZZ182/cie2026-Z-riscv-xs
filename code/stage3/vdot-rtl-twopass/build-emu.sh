#!/usr/bin/env bash
set -euo pipefail

if (( $# != 3 )); then
  echo "usage: NEMU_HOME=/path/to/NEMU $0 XIANGSHAN CONFIG OUTPUT_DIR" >&2
  exit 2
fi
: "${NEMU_HOME:?Set NEMU_HOME to the reference NEMU checkout}"
xs=$(realpath "$1")
config=$2
mkdir -p "$3"
out=$(realpath "$3")
[[ "$out" != "$xs" && "$out" != "$xs/build" ]]
cd "$xs"
export NOOP_HOME=$out
make sim-verilog BUILD_DIR="$out" CONFIG="$config" WITH_DRAMSIM3=0 \
  JVM_XMX="${JVM_XMX:-9G}" JVM_XSS=8m

common_rtl=$(find "$xs/difftest/src/test/vsrc/common" -type f \
  \( -name '*.v' -o -name '*.sv' \) -printf '%p ')
make -j"${JOBS:-10}" -C difftest emu BUILD_DIR="$out" DESIGN_DIR="$out" SIM_TOP=SimTop \
  NUM_CORES=1 RTL_SUFFIX=sv WITH_DRAMSIM3=0 WITH_CHISELDB=0 WITH_CONSTANTIN=0 OPT_FAST=-O1 \
  GEN_CSRC_DIR="$out/build/generated-src" GEN_VSRC_DIR="$out/build/generated-src" \
  "SIM_VSRC=$xs/K07.sv $common_rtl"
