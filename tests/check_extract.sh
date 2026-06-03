#!/usr/bin/env bash
# M1 acceptance gate: the native C++ metallib reader must extract byte-identical
# AIR blobs to the proven Python reference (tools/extract_metallib.py), across
# the entire corpus. Any byte-diff or per-file count mismatch fails the run.
#
# Usage:  tests/check_extract.sh
# Env:    AIRLIFT_CORPUS  (default ~/darling/games/mina/extracted/mac_msl_shaders)
#         AIRLIFT         (default ./build/airlift)
set -euo pipefail

CORPUS="${AIRLIFT_CORPUS:-$HOME/darling/games/mina/extracted/mac_msl_shaders}"
AIRLIFT="${AIRLIFT:-./build/airlift}"
TOOLS="$(cd "$(dirname "$0")/.." && pwd)/tools"

[ -x "$AIRLIFT" ] || { echo "no airlift binary: $AIRLIFT (build first)"; exit 1; }
[ -d "$CORPUS" ]  || { echo "no corpus dir: $CORPUS"; exit 1; }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

total=0 ok=0 fail=0
for mlib in "$CORPUS"/*.metallib; do
  total=$((total + 1))
  base="$(basename "$mlib" .metallib)"
  cdir="$work/cpp/$base"; pdir="$work/py/$base"
  mkdir -p "$cdir" "$pdir"

  "$AIRLIFT" extract "$mlib" -o "$cdir" >/dev/null
  python3 "$TOOLS/extract_metallib.py" "$mlib" "$pdir" >/dev/null

  # Same set of .air files?
  cset="$(cd "$cdir" && ls | sort)"
  pset="$(cd "$pdir" && ls | sort)"
  if [ "$cset" != "$pset" ]; then
    echo "FAIL $base: extracted file set differs"
    echo "  cpp: $cset"; echo "  py : $pset"
    fail=$((fail + 1)); continue
  fi

  # Byte-identical contents?
  diff_found=0
  for air in "$cdir"/*.air; do
    if ! cmp -s "$air" "$pdir/$(basename "$air")"; then
      echo "FAIL $base: $(basename "$air") differs"
      diff_found=1
    fi
  done
  if [ "$diff_found" -eq 0 ]; then ok=$((ok + 1)); else fail=$((fail + 1)); fi
done

echo "------------------------------------------------------------"
echo "metallibs: $total   byte-identical: $ok   failed: $fail"
[ "$fail" -eq 0 ] && { echo "PASS (all $total byte-identical to Python)"; exit 0; }
echo "FAIL ($fail mismatched)"; exit 1
