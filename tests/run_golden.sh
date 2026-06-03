#!/usr/bin/env bash
# Golden test: lift one shader and compare against gothic's known-good GLSL ES.
#
# Mina ships BOTH a Mac build (the .metallib corpus) and a Linux/Vulkan build
# (whose SPIR-V -> spirv-cross produced the GLSL ES in shaders_gles/). So for each
# shader we have ground truth. This drives airlift toward a correct answer.
#
# Usage:  tests/run_golden.sh <shader-base>      e.g.  tests/run_golden.sh copy.frag
#
# Requires `airlift lift` (not yet implemented) — this is the harness it will use.
set -euo pipefail

BASE="${1:?usage: run_golden.sh <shader-base>  (e.g. copy.frag)}"

CORPUS="${AIRLIFT_CORPUS:-$HOME/darling/games/mina/extracted/mac_msl_shaders}"
GOLDEN="${AIRLIFT_GOLDEN:-$HOME/darling/ports/gothic/shaders_gles}"
AIRLIFT="${AIRLIFT:-./build/airlift}"
# Default to airlift's own vendored, version-pinned tools (built under build/);
# both are overridable via env. See vendor/ + CMakeLists.txt.
SPIRV_CROSS="${SPIRV_CROSS:-./build/vendor/SPIRV-Cross/spirv-cross}"
SPIRV_VAL="${SPIRV_VAL:-./build/vendor/SPIRV-Tools/tools/spirv-val}"
TOOLS="$(cd "$(dirname "$0")/.." && pwd)/tools"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

mlib="$CORPUS/$BASE.metallib"
gold="$GOLDEN/$BASE.glsl"
[ -f "$mlib" ] || { echo "no metallib: $mlib"; exit 1; }
[ -f "$gold" ] || { echo "no golden GLSL: $gold"; exit 1; }

# 1. unwrap container -> .air
python3 "$TOOLS/extract_metallib.py" "$mlib" "$work" >/dev/null
air="$(ls "$work"/*.air | head -1)"

# 2. AIR -> SPIR-V  (the airlift step under construction)
"$AIRLIFT" lift "$air" -o "$work/out.spv"

# 3. validate the module before trusting it downstream
"$SPIRV_VAL" "$work/out.spv"

# 4. SPIR-V -> GLSL ES 3.10  (reused, unmodified)
"$SPIRV_CROSS" "$work/out.spv" --version 310 --es --output "$work/out.glsl"

# 5. compare against ground truth
echo "=== diff (ours vs golden $BASE) ==="
diff -u "$gold" "$work/out.glsl" && echo "MATCH" || echo "DIFF (review above)"
