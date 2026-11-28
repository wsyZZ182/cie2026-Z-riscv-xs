#!/usr/bin/env bash
set -euo pipefail

if (( $# != 1 )); then
  echo "usage: $0 /path/to/isolated/XiangShan" >&2
  exit 2
fi
xs=$(realpath "$1")
stage3=$(cd "$(dirname "$0")" && pwd)
stage2=$stage3/../../stage2/vdot-rtl/yunsuan/src/main/scala/yunsuan
yun=$xs/yunsuan/src/main/scala
[[ "$(git -C "$xs" rev-parse HEAD)" == 16ae9ddcda54fc9a2fddffad73174cf793ac7814 ]]
[[ "$(git -C "$xs/yunsuan" rev-parse HEAD)" == cadd3c2f43096e253d61296b33ac697be8354e29 ]]
git -C "$xs" apply --check "$stage3/xiangshan-base-integration.patch" "$stage3/k07-og2-reservation.patch"
git -C "$xs" apply "$stage3/xiangshan-base-integration.patch" "$stage3/k07-og2-reservation.patch"

# Strip a checkout's optional CRLF conversion so the staged source is byte-identical.
copy_source() {
  install -d "$(dirname "$2")"
  sed 's/\r$//' "$1" > "$2"
}
for name in package.scala vector/VectorALU/{VAluBundles,VAluDecode,VIAlu}.scala; do
  copy_source "$stage2/$name" "$yun/yunsuan/$name"
done
copy_source "$stage3/VDotCore.scala" "$yun/yunsuan/vector/vdot/VDotCore.scala"
copy_source "$stage3/VDotFu.scala" "$yun/yunsuan/vector/VectorALU/VDotFu.scala"
copy_source "$stage3/K07_blackbox.scala" "$yun/k07/K07.scala"
unzip -p "$stage3/../../stage2/K07_TEAM_HANDOFF_20261106_v2.zip" 01_K07/rtl/K07.sv > "$xs/K07.sv"
printf '%s  %s\n' b854caedd3d9847cd7f6ea569bfb4439f4ad73e0aa185449aaf82bb15ac0b0a8 "$xs/K07.sv" | sha256sum --check
