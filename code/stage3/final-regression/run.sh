#!/usr/bin/env bash
set -euo pipefail

if (( $# != 4 )); then
  echo "usage: AM_HOME=/path/to/nexus-am $0 EMU NEMU_SO K07_SV OUTPUT_DIR" >&2
  exit 2
fi
: "${AM_HOME:?Set AM_HOME to a configured nexus-am checkout}"
emu=$(realpath "$1")
reference=$(realpath "$2")
k07=$(realpath "$3")
mkdir -p "$4"
out=$(realpath "$4")
repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
old="$repo/code/stage2/vdot-test"
extra="$repo/code/stage3/final-regression"
bench="$repo/code/stage3/bench/final-k07"

{
  date -Is
  git -C "$repo" rev-parse HEAD
  git -C "$AM_HOME" rev-parse HEAD
  sha256sum "$emu" "$reference" "$k07"
  for source in VDotFu.scala VDotCore.scala K07_blackbox.scala k07-og2-reservation.patch; do
    printf '%s  %s\n' \
      "$(git -C "$repo" show "HEAD:code/stage3/vdot-rtl-twopass/$source" | sha256sum | cut -d ' ' -f 1)" \
      "$source (Git blob)"
  done
} > "$out/manifest.txt"

run() {
  local directory=$1 name=$2
  shift 2
  local image="$directory/build/$name-riscv64-xs.bin"
  printf '%q ' make -C "$directory" ARCH=riscv64-xs mainargs= >> "$out/manifest.txt"
  printf '\n' >> "$out/manifest.txt"
  make -C "$directory" ARCH=riscv64-xs mainargs= > "$out/$name-build.txt" 2>&1
  sha256sum "$image" >> "$out/manifest.txt"
  simulate "$name" "$image" "$@"
}

simulate() {
  local name=$1 image=$2
  shift 2
  local argv=("$emu" -i "$image" --diff "$reference" "$@")
  printf '%q ' "${argv[@]}" >> "$out/manifest.txt"
  printf '\n' >> "$out/manifest.txt"
  "${argv[@]}" > "$out/$name.txt" 2>&1
  grep -q 'Difftest enabled' "$out/$name.txt"
  grep -q 'HIT GOOD TRAP' "$out/$name.txt"
  ! grep -Eq 'DIFF TEST FAILED|^FAIL |Assertion failed' "$out/$name.txt"
}

run "$old" vdot-test
python3 - "$out/vdot-test.txt" <<'PY'
import re
import sys

with open(sys.argv[1], encoding="utf-8", errors="replace") as stream:
    log = stream.read()
expected = [136, -136, 2032, 10, 36, 10, -128, -36, -2048,
            2147483647, 5, 0x11223344, 0x80000000]
checks = re.findall(r"^e(?:8|16|32) [^\n]*?: c0=(0x[0-9a-fA-F]+|-?\d+)\b", log, re.M)
actual = [int(value, 0) for value in checks]
if actual != expected or "c0=0x80000000 vxsat_csr=1" not in log:
    raise SystemExit(f"Expected 13 matching archived cases and vxsat readback, got {actual}")
PY
run "$extra" final-regression
test "$(grep -c '^PASS ' "$out/final-regression.txt")" -eq 7
simulate final-regression-trace "$extra/build/final-regression-riscv64-xs.bin" \
  --dump-commit-trace "--log-begin=${TRACE_BEGIN:-0}" "--log-end=${TRACE_END:-10000}"
grep -Eq 'inst 1211b157 wen 1 dst 02 data [[:xdigit:]]{8}fffffbed' "$out/final-regression-trace.txt"
grep -Eq 'inst 1251b257 wen 1 dst 04 data [[:xdigit:]]{8}00000043' "$out/final-regression-trace.txt"
run "$bench" final-k07-bench
test "$(grep -c '^E\(8\|16\),' "$out/final-k07-bench.txt")" -eq 48
