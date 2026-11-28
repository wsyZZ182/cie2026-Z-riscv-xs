#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 4 ]]; then
  echo "Usage: $0 /path/to/build/emu /path/to/NEMU /path/to/test.bin /path/to/new-output-dir" >&2
  exit 2
fi

emu=$(realpath -e "$1")
export NEMU_HOME
NEMU_HOME=$(realpath -e "$2")
image=$(realpath -e "$3")
reference="$NEMU_HOME/build/riscv64-nemu-interpreter-so"
[[ -x "$emu" && -f "$image" && -r "$reference" ]] || {
  echo "Missing executable, test image, or NEMU reference library" >&2
  exit 2
}
mkdir -- "$4"
output=$(realpath -e "$4")

{
  sha256sum "$emu" "$reference" "$image"
  printf 'NEMU_HOME=%q\n' "$NEMU_HOME"
  printf 'Command: '
  printf '%q ' "$emu" -i "$image" --dump-commit-trace
  printf '\n'
} > "$output/run-inputs.txt"

# Capture the emulator output and any trace files written to its working directory.
cd "$output"
"$emu" -i "$image" --dump-commit-trace 2>&1 | tee emu.log
grep -F "The reference model is $reference" emu.log
grep -F 'Difftest enabled' emu.log
grep -F 'HIT GOOD TRAP' emu.log

python3 - emu.log <<'PY' | tee result.txt
import re
import sys
from pathlib import Path

log = Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace")
expected = [136, -136, 2032, 10, 36, 10, -128, -36, -2048,
            2147483647, 5, 0x11223344, 0x80000000]
cases = re.findall(r"(?m)^e(?:8|16|32) [^\n]*?c0=(0x[0-9a-fA-F]+|-?\d+)\b", log)
actual = [int(value, 0) for value in cases]
if actual != expected:
    sys.exit(f"Unexpected 13-case output: {actual}, expected {expected}")
if not re.search(r"c0=0x80000000\s+vxsat_csr=1\b", log, re.IGNORECASE):
    sys.exit("Missing expected vxsat readback")
print("PASS: 13/13 result checks, expected NEMU reference, DiffTest, and GOOD TRAP")
PY
