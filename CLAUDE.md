# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

> **You are likely starting this project cold.** Read this whole file first — it
> captures decisions, locations, and hard-won facts from the exploration that led
> to this project, so you don't re-derive (or relitigate) them. The companion docs
> under `docs/` hold the technical detail.

---

## What `airlift` is

**airlift lifts Apple Metal AIR bitcode (extracted from `.metallib`) into SPIR-V.**

"Lift" is the compiler term for translating one IR into another — here, Apple's AIR
(which *is* LLVM bitcode) → Khronos SPIR-V. Once a shader is SPIR-V, the mature,
battle-tested **SPIRV-Cross** turns it into GLSL ES. So airlift owns exactly one hop:

```
.metallib ──[airlift]──▶ .spv ──[SPIRV-Cross]──▶ GLSL ES 3.10
            (this repo)          (reused, unmodified)
```

We do **not** write the SPIR-V→GLSL-ES half — SPIRV-Cross does it better than we ever
would. airlift exists because the *front* half (getting Metal shaders into SPIR-V)
has no open-source solution.

## Why this exists (the Darling / Gothic context)

Darling (macOS-on-Linux) has a **Gothic** game-engine port whose renderer runs on
**OpenGL ES 3.10**. Its shader pipeline (`~/darling/ports/gothic/tools/build_shaders.py`)
takes **SPIR-V** and runs `spirv-cross --version 310 --es` to get GLSL ES, then applies
Mali-specific hardening. Today that SPIR-V is *harvested from each game's Linux/Vulkan
build*. But **Mac-only titles ship no Vulkan build — only compiled `.metallib`**. airlift
fills that gap: `metallib → SPIR-V`, feeding the *same proven pipeline*.

The seam already exists: `build_shaders.py` accepts a directory of `.spv` as input.
**airlift's output directory is that input.** Everything downstream is untouched.

## The crucial insight (why this is tractable)

Apple's metal compiler already did the hard parts. The AIR inside a `.metallib` is
**optimized, type-resolved, SSA LLVM IR** — a near-sibling of SPIR-V (both are SSA).
So airlift is **not a compiler**; it is an *IR transcriber* with three lookup tables
plus one structural transform:

1. **air.* intrinsics → SPIR-V ops / GLSL.std.450 ext-insts** (~33 distinct; most are 1:1)
2. **!air.* metadata roles → SPIR-V decorations / storage classes** (~24 roles; all standard)
3. **LLVM body opcodes → SPIR-V ops** (~17; standard SSA: fmul, shufflevector, phi, …)
4. **Structural transform**: Metal passes shader I/O as *function arguments*; SPIR-V uses
   *global interface variables* + an `OpEntryPoint` + decorations. The `!air.*` metadata
   hands us everything needed to do this lowering.

The whole surface is **enumerated from the real corpus** in `docs/air-mapping.md`. The
corpus is 117 fixed shaders (96 fragment, 21 vertex — **no compute**), so the surface is
finite and small. See `docs/examples/*.ll` for real disassemblies.

**The one genuine risk:** reconstructing SPIR-V *structured* control flow
(`OpSelectionMerge`/`OpLoopMerge`/`OpPhi`) from LLVM's CFG. It's the classic hard part of
any LLVM→SPIR-V path, but light here (73 `phi` total across 117 shaders; control flow is
simple if/else, reducible). Prototype this early — see `docs/examples/selectionOutlines_MSAA.frag.ll`
(the most control-flow-heavy shader in the corpus, 11 phis).

---

## Key external locations (you will need these constantly)

| What | Path | Notes |
|---|---|---|
| **Shader corpus** | `~/darling/games/mina/extracted/mac_msl_shaders/` | 117 `.metallib`; names map 1:1 onto gothic's GLES shaders. `MANIFEST.txt` lists offsets/names + the `<-` source `.metal` each came from. |
| **Validation oracle (GLSL-ES)** | `~/darling/ports/gothic/shaders_gles/*.glsl` | **Known-good GLSL ES 3.10** for these *same* shaders, from the Vulkan build. Golden output. |
| **Validation oracle (SPIR-V)** | (extracted by `build_shaders.py` from the Vulkan `shaders.pak.yc`) | Known-good SPIR-V for the same shaders — compare our SPIR-V structure against it. |
| **Downstream pipeline** | `~/darling/ports/gothic/tools/build_shaders.py` | Consumes a dir of `.spv`. airlift feeds this. |
| **SPIRV-Cross (prebuilt)** | `~/darling/vendor/SPIRV-Cross/build/spirv-cross` | Working CLI. Also static libs `libspirv-cross-*.a` + C API header `spirv_cross_c.h` in the source dir. |
| **gothic runtime loader** | `~/darling/ports/gothic/src/rhi_gles/gl_program.cpp` | Shows what the runtime expects (reflection JSON, binding remap, Y-flip). |

## Toolchain on this machine (verified)

- **LLVM 20.1.8** — `/usr/bin/{llvm-dis,llvm-as,llvm-bcanalyzer,opt}`, clang 20, and the
  libraries for `find_package(LLVM)`. **Confirmed: stock LLVM 20 reads this corpus's AIR**
  (`metalfe-32023.101`) without patches. (Watch for bitcode-version drift on *other* games.)
- **glslang 15.3.0** — `/usr/bin/glslang`, `glslangValidator`. Present.
- **SPIRV-Headers / SPIRV-Tools / SPIRV-Cross — VENDORED.** All three live as git
  submodules under `vendor/`, pinned to `vulkan-sdk-1.4.350.0`, and are built by our own
  CMake (`add_subdirectory`). airlift links `SPIRV-Tools-static` + `SPIRV-Tools-opt` +
  `SPIRV-Headers::SPIRV-Headers` (includes propagate via the targets — no manual `-I`).
  The build also produces the CLIs that are otherwise absent on this box:
  `build/vendor/SPIRV-Tools/tools/spirv-{val,as,dis,opt,…}` and
  `build/vendor/SPIRV-Cross/spirv-cross`. The golden harness uses these by default.
  - We deliberately do **not** use the system `spirv-tools-libs`: it ships no headers and
    an unpinned version. Vendoring gives reproducible, header-complete SPIR-V emission +
    validation, and keeps downstream GLSL-ES comparable to darling (same SDK snapshot).

---

## Repository layout

```
airlift/
├── CLAUDE.md                 # this file
├── README.md                 # short human-facing intro
├── CMakeLists.txt            # find_package(LLVM); add_subdirectory the vendor/ SPIRV stack
├── cmake/                    # toolchain / find-module helpers
├── vendor/                   # git submodules, pinned to vulkan-sdk-1.4.350.0
│   ├── SPIRV-Headers/        # spirv.hpp + GLSL.std.450.h enums (emission)
│   ├── SPIRV-Tools/          # validator + optimizer (+ spirv-val/as/dis/opt CLIs)
│   └── SPIRV-Cross/          # SPIR-V → GLSL-ES (+ spirv-cross CLI), unmodified
├── docs/
│   ├── air-mapping.md        # THE SPEC: the 3 mapping tables (intrinsic/metadata/opcode → SPIR-V)
│   ├── pipeline.md           # end-to-end pipeline + how airlift slots into gothic
│   ├── references.md         # RE resources (metallib format, AIR, SPIR-V, SPIRV-Cross)
│   └── examples/*.ll         # real disassembled AIR from the corpus (committed references)
├── src/
│   ├── main.cpp              # CLI: `airlift inspect <file.air>` works today; `lift` is the goal
│   ├── metallib/             # MTLB container unwrap (.metallib → AIR bitcode blobs)
│   ├── air/                  # LLVM bitcode load + !air.* metadata model
│   ├── spirv/                # SPIR-V emission: intrinsic table, translator, CFG structurizer
│   └── util/                 # shared helpers
├── tools/
│   └── extract_metallib.py   # standalone Python extractor (proven against the corpus)
└── tests/
    └── run_golden.sh         # metallib → our .spv → spirv-val → spirv-cross → diff vs gothic's golden GLSL
```

---

## Build & run

```bash
git submodule update --init --recursive   # fetch the vendor/ SPIRV stack (first time only)
cmake -S . -B build -G Ninja              # finds system LLVM 20; pulls in vendor/ via add_subdirectory
cmake --build build                       # builds airlift + SPIRV-Tools/Cross libs & CLIs
./build/airlift inspect docs/examples/copy.frag.ll   # works on .air or .ll today
```

Inspecting a shader by hand (no build needed):
```bash
python3 tools/extract_metallib.py ~/darling/games/mina/extracted/mac_msl_shaders/copy.frag.metallib /tmp/out
llvm-dis /tmp/out/*.air -o -        # readable AIR IR
```

Running the golden harness (once `lift` works):
```bash
tests/run_golden.sh copy.frag       # lift → spirv-cross → diff against shaders_gles/copy.frag.glsl
```

---

## Validation strategy: Mina is the Rosetta Stone

Mina the Hollower ships **both** a Mac build (the `.metallib` corpus) **and** a Linux/Vulkan
build (the SPIR-V + the resulting GLSL ES in `shaders_gles/`). It therefore gives us
**ground truth on both ends** for the very same shaders. Use it relentlessly:

- For each shader: `metallib → airlift → .spv → spirv-cross --version 310 --es → GLSL-ES`,
  then **diff against `~/darling/ports/gothic/shaders_gles/<name>.glsl`**.
- Compare airlift's SPIR-V *structure* against the Vulkan build's `.spv` for the same shader.
- `spirv-val` every module airlift emits (vendored CLI built at
  `build/vendor/SPIRV-Tools/tools/spirv-val`; `run_golden.sh` runs it automatically).

Mina doesn't *need* the Metal path — but it's the perfect vehicle to **build and prove**
airlift, because we can check our work against a known-correct answer at every step.

---

## Decisions already made — do NOT relitigate

These were settled during exploration. If you think one is wrong, say why explicitly;
don't silently reopen them.

- **Language: C++.** The input is LLVM bitcode → we want LLVM's first-class C++ API
  (`BitcodeReader`, `Module`/`Function`/`Instruction`/`NamedMDNode`). It's an **offline,
  build-time tool** (runs on a dev box, emits `.spv`), so static-linking / embedded-ARM /
  cross-compile concerns *do not apply*. The whole ecosystem (LLVM, SPIRV-Tools, SPIRV-Cross)
  is C++. (Rust/OCaml would mean bridging LLVM's huge C++ API over the thinner C API for no
  gain. This reversed an earlier Rust lean *because the constraints changed* to bitcode-in /
  offline.)
- **Seam = SPIR-V.** SPIRV-Cross owns SPIR-V→GLSL-ES and stays **unmodified**. We never fork it.
- **NOT building into SPIRV-Cross.** It has no frontend / high-level-language plug-in point;
  its internal IR *is* parsed SPIR-V. Adding an AIR frontend would be an invasive permanent
  fork of a vendored upstream dep. The clean seam is the `.spv` binary.
- **NOT parsing MSL source. NOT using msl2glsl.** There is **no MSL source** for this corpus —
  only compiled `.metallib`. An MSL-source parser is the wrong tool. (The old `~/msl2glsl`
  checkout that seeded this idea is irrelevant here and intentionally left behind.)
- **NOT building on spirv-llvm-translator as the core.** It is OpenCL/compute-oriented and weak
  exactly where our work concentrates (graphics interface variables + decorations), and expects
  its own LLVM dialect. A one-day spike to confirm is fine; expect to emit SPIR-V directly via
  the SPIRV-Tools builder.

## Output dialect conventions (match what gothic expects)

- Emit **Vulkan-flavored SPIR-V**: explicit `Location` decorations; descriptor `set`/`binding`
  derived from AIR `air.location_index`; **std140** UBO blocks (offsets from
  `air.struct_type_info` / `air.arg_type_size`); **separate** vertex & fragment modules
  (that's why downstream uses ES **3.10**, not 3.00 — location-based varying linking).
- **Do NOT** add a `gl_Position` Y-flip — gothic's runtime appends it at load
  (`gl_program.cpp`). The Metal *texture* V-flip (`1.0 - uv.y`) is already baked into shader
  bodies; leave it.
- **Do NOT** try to resolve `(set,binding)` collisions — gothic's runtime remaps bindings to GL
  slots via the reflection JSON. Just emit faithful set/binding from the AIR metadata.

---

## Current status & next steps

**Status:** scaffold. `airlift inspect` (dump AIR module + metadata) is the working first
increment; `airlift lift` (the actual translation) is unimplemented.

Suggested order:
1. **Fill `docs/air-mapping.md`** — complete the three tables. This is the project spec; with
   it, the rest is mechanical. (Surface is already enumerated there; finish the SPIR-V column.)
2. **CFG audit** — confirm every corpus shader's control flow is reducible/simple; design the
   structurizer against `selectionOutlines_MSAA.frag.ll` first.
3. **`src/metallib`** — port `tools/extract_metallib.py` to C++ (or shell out initially).
4. **`src/air`** — load bitcode, decode `!air.fragment`/`!air.vertex` into a clean interface model.
5. **`src/spirv`** — minimal end-to-end on `copy.frag` (texture sample + pow): emit SPIR-V,
   `spirv-val`, `spirv-cross`, diff vs golden. Then widen intrinsic/metadata coverage.
6. Wire `tests/run_golden.sh` into a per-shader pass/fail sweep over all 117.
