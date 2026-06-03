#!/usr/bin/env python3
"""airlift corpus acceptance sweep — the Stage C / M7 scoreboard.

For every .metallib in the Mina corpus, run the full airlift pipeline and grade
it against three gates, using Mina's Linux/Vulkan build as the oracle:

  1. val   — does `airlift lift` produce a module that passes spirv-val?
  2. reflect — does the SPIR-V's interface match the oracle .spv's (entry stage,
               input/output (type,location) sets, UBO block size + member
               layout, resource counts)? Naming and set/binding NUMBERS are
               ignored on purpose: gothic remaps bindings via reflection JSON,
               and we emit Vulkan-style separate image+sampler vs the oracle's
               combined sampler2D (so #images == #combined-textures).
  3. glsl  — does spirv-cross --version 310 --es emit GLSL whose semantic-call
             multiset (texture/texelFetch/mix/pow/.../discard/gl_Position/
             gl_FragDepth) matches the golden shaders_gles/<name>.glsl? Exact
             text differs by design (SSA names, struct wrappers), so we compare
             the operation content, not the spelling.

The 3 Mac-only shaders (selectionOutlines{,_MSAA}.frag, selectionOutlines.vert)
have no oracle/golden -> graded on val only (and noted).

Written in Python (not a shell while-loop) per the verified harness quirk: shell
loops auto-background here and yield empty output.
"""
import glob
import json
import os
import re
import subprocess
import sys
import tempfile

HOME = os.path.expanduser("~")
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORPUS = os.environ.get(
    "AIRLIFT_CORPUS", f"{HOME}/darling/games/mina/extracted/mac_msl_shaders")
GOLDEN = os.environ.get("AIRLIFT_GOLDEN", f"{HOME}/darling/ports/gothic/shaders_gles")
ORACLE = os.environ.get("AIRLIFT_ORACLE", f"{ROOT}/tests/oracle/spirv")
AIRLIFT = os.environ.get("AIRLIFT", f"{ROOT}/build/airlift")
SPIRV_CROSS = os.environ.get("SPIRV_CROSS", f"{ROOT}/build/vendor/SPIRV-Cross/spirv-cross")
SPIRV_VAL = os.environ.get("SPIRV_VAL", f"{ROOT}/build/vendor/SPIRV-Tools/tools/spirv-val")
EXTRACT = f"{ROOT}/tools/extract_metallib.py"

# Mac-only shaders: shipped only in the Mac build, so no Vulkan oracle/golden.
MAC_ONLY = {"selectionOutlines.frag", "selectionOutlines_MSAA.frag",
            "selectionOutlines.vert"}

# GLSL semantic calls whose presence/count we compare against the golden.
SEM_CALLS = ["texture", "texelFetch", "textureSize", "textureLod", "mix", "pow",
             "clamp", "floor", "abs", "sign", "fract", "mod", "dFdx", "dFdy",
             "fwidth", "dot", "sqrt", "inversesqrt", "discard", "gl_Position",
             "gl_FragDepth", "gl_VertexID"]


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def reflect(spv):
    r = run([SPIRV_CROSS, spv, "--reflect"])
    if r.returncode != 0:
        return None
    try:
        return json.loads(r.stdout)
    except json.JSONDecodeError:
        return None


def io_set(entries):
    """Set of (type, location) for inputs/outputs — name-independent."""
    return frozenset((e.get("type"), e.get("location")) for e in entries or [])


def ubo_shapes(refl):
    """Multiset of (block_size, member (type,offset) tuple) — name/binding-free.

    Returned as a sorted list so it can be compared/subset-tested. The Vulkan
    build declares cross-stage-shared cbuffers in every stage even when unused;
    the Mac AIR strips buffers a stage doesn't reference. So airlift's UBO set is
    legitimately a SUBSET of the oracle's. A reflect match therefore requires
    ours ⊆ oracle (every UBO we emit has a matching oracle layout); oracle-only
    UBOs are expected-unused, not a bug.
    """
    out = []
    types = refl.get("types", {})
    for u in refl.get("ubos", []) or []:
        members = types.get(u.get("type"), {}).get("members", [])
        shape = tuple(sorted((m.get("type"), m.get("offset", 0)) for m in members))
        out.append((u.get("block_size"), shape))
    return sorted(out, key=lambda x: (x[0] or 0, x[1]))


def resource_count(refl):
    """Texture/sampler resource count, normalizing combined vs separate.

    Oracle uses combined `textures` (sampler2D); we emit Vulkan-style
    `separate_images` + `separate_samplers`. Compare #distinct images.
    """
    imgs = len(refl.get("separate_images", []) or []) + \
        len(refl.get("textures", []) or [])
    return imgs


def reflect_match(ours, oracle):
    a, b = reflect(ours), reflect(oracle)
    if a is None or b is None:
        return False, "reflect-parse-fail"
    ea = a.get("entryPoints", [{}])[0]
    eb = b.get("entryPoints", [{}])[0]
    if ea.get("mode") != eb.get("mode"):
        return False, f"stage {ea.get('mode')}!={eb.get('mode')}"
    if io_set(a.get("inputs")) != io_set(b.get("inputs")):
        return False, "inputs"
    if io_set(a.get("outputs")) != io_set(b.get("outputs")):
        return False, "outputs"
    # Every UBO we emit must have a matching layout in the oracle (subset);
    # oracle-only UBOs are cross-stage-shared buffers the Mac AIR stripped.
    ours, oracle = ubo_shapes(a), ubo_shapes(b)
    leftover = list(oracle)
    for s in ours:
        if s in leftover:
            leftover.remove(s)
        else:
            return False, "ubo-layout-mismatch"
    if resource_count(a) > resource_count(b):
        return False, "texture-count"
    if ours != oracle or resource_count(a) != resource_count(b):
        return True, f"subset(+{len(leftover)}ubo)"  # match modulo unused decls
    return True, "ok"


def sem_multiset(text):
    # strip comments + string-ish noise, count whole-word semantic calls
    text = re.sub(r"//.*", "", text)
    counts = {}
    for tok in SEM_CALLS:
        counts[tok] = len(re.findall(r"\b" + re.escape(tok) + r"\b", text))
    return counts


def glsl_match(ours_spv, golden_path):
    r = run([SPIRV_CROSS, ours_spv, "--version", "310", "--es"])
    if r.returncode != 0:
        return False, "spirv-cross-fail:" + r.stderr.strip().split("\n")[-1][:40]
    with open(golden_path) as f:
        gold = f.read()
    a, b = sem_multiset(r.stdout), sem_multiset(gold)
    diffs = {k: (a[k], b[k]) for k in SEM_CALLS if a[k] != b[k]}
    if diffs:
        return False, "; ".join(f"{k}:{v[0]}vs{v[1]}" for k, v in diffs.items())
    return True, "ok"


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else None
    rows = []
    for mlib in sorted(glob.glob(f"{CORPUS}/*.metallib")):
        base = os.path.basename(mlib)[:-len(".metallib")]
        if only and only not in base:
            continue
        row = {"base": base, "val": "-", "reflect": "-", "glsl": "-", "note": ""}
        with tempfile.TemporaryDirectory() as d:
            run(["python3", EXTRACT, mlib, d])
            airs = glob.glob(f"{d}/*.air")
            if not airs:
                row["note"] = "no-air"
                rows.append(row)
                continue
            spv = f"{d}/out.spv"
            lift = run([AIRLIFT, "lift", airs[0], "-o", spv])
            if lift.returncode != 0:
                row["val"] = "LIFT-FAIL"
                row["note"] = lift.stderr.strip().split("\n")[-1][:50]
                rows.append(row)
                continue
            v = run([SPIRV_VAL, spv])
            row["val"] = "PASS" if v.returncode == 0 else "FAIL"
            if v.returncode != 0:
                row["note"] = v.stderr.strip().split("\n")[0][:50]

            oracle = f"{ORACLE}/{base}.spv"
            golden = f"{GOLDEN}/{base}.glsl"
            if base in MAC_ONLY:
                row["reflect"] = row["glsl"] = "n/a"
                row["note"] = (row["note"] + " mac-only").strip()
            else:
                if os.path.exists(oracle):
                    ok, why = reflect_match(spv, oracle)
                    row["reflect"] = "MATCH" if ok else "DIFF"
                    if why != "ok":
                        row["note"] = (row["note"] + " r:" + why).strip()
                else:
                    row["reflect"] = "no-oracle"
                if os.path.exists(golden):
                    ok, why = glsl_match(spv, golden)
                    row["glsl"] = "MATCH" if ok else "DIFF"
                    if not ok:
                        row["note"] = (row["note"] + " g:" + why).strip()
                else:
                    row["glsl"] = "no-golden"
        rows.append(row)

    # scoreboard
    def count(field, val):
        return sum(1 for r in rows if r[field] == val)

    n = len(rows)
    print(f"\n{'shader':<46} {'val':<10} {'reflect':<10} {'glsl':<8} note")
    print("-" * 110)
    for r in rows:
        flag = "" if (r["val"] == "PASS" and r["reflect"] in ("MATCH", "n/a")
                      and r["glsl"] in ("MATCH", "n/a")) else "  <--"
        print(f"{r['base']:<46} {r['val']:<10} {r['reflect']:<10} "
              f"{r['glsl']:<8} {r['note']}{flag}")
    print("-" * 110)
    print(f"total {n} | val PASS {count('val','PASS')} | "
          f"reflect MATCH {count('reflect','MATCH')} "
          f"(n/a {count('reflect','n/a')}) | "
          f"glsl MATCH {count('glsl','MATCH')} (n/a {count('glsl','n/a')})")


if __name__ == "__main__":
    main()
