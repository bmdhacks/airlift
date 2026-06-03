# airlift — Master Implementation Plan

> This is the durable, broad plan for airlift. It is the anchor for per-milestone **sub-phase
> planning** sessions (one per M1–M7). Keep it current as milestones land.

## Context

airlift lifts Apple Metal **AIR bitcode** (LLVM bitcode extracted from `.metallib`) into Khronos
**SPIR-V**, so the unmodified, battle-tested **SPIRV-Cross** can finish the job to GLSL ES 3.10.
This fills the one gap with no open-source solution: getting compiled Mac-only Metal shaders into
SPIR-V. Downstream, Darling's Gothic port (`build_shaders.py`) already consumes a directory of
`.spv` — **airlift's output is that input; nothing downstream changes.**

Mina is the Rosetta Stone: it ships **both** the Mac `.metallib` corpus **and** a Linux/Vulkan
build, so we have **ground-truth SPIR-V** for the same shaders (packed in
`~/darling/games/mina/mina-linux/data/shaders.pak.yc`, extractable 1:1 by name). The golden
`shaders_gles/*.glsl` were themselves produced by `spirv-cross` *from* that SPIR-V — so the `.spv`
is the tighter, earlier oracle and we validate against it directly (see Verification).

Today the repo is a scaffold: `airlift inspect` works, `AirModule::parse()` works, the vendored
SPIRV-Tools/Headers/Cross stack builds, and `tests/run_golden.sh` is ready — but the two cores
(`MetallibReader`, `translateToSpirv`) are stubs. The spec (`docs/air-mapping.md`) is complete:
the lift is an **IR transcription** = three lookup tables + one structural transform, enumerated
from a finite 117-shader corpus (96 fragment, 21 vertex, **no compute**). The one genuine risk is
reconstructing SPIR-V *structured* control flow from LLVM's CFG — but the corpus is reducible
(straight-line, a few if/else diamonds, one loop).

**Goal:** a reusable C++ **library** (`airlift_core`) plus a **CLI** on top, that convert AIR Mac
shaders to SPIR-V shaders, validated and proven against Mina's ground-truth SPIR-V / GLSL-ES oracle.

## Decisions (settled)

- **Durable plan** lives at `docs/PLAN.md` (this file), beside `air-mapping.md`/`pipeline.md`.
- **SPIR-V emission = hand-rolled binary word builder** over SPIRV-Headers enums (`spv::Op`,
  `spv::Decoration`, `GLSLstd450`), with id allocation + structural type/constant caching + ordered
  section buffers, then in-process `spvtools::Validate`. (SPIRV-Tools exposes **no** public
  construction builder — only assembler/validator/optimizer — so the CLAUDE.md "SPIRV-Tools
  builder" phrasing resolves to this. `spirv-dis` is used only for the `--emit-asm` debug dump.)
  Target **SPIR-V 1.0 / `SPV_ENV_VULKAN_1_0`** to match the conservative GLSL-ES path.
- **Library = C++-only static lib.** No C API (consumers are this CLI + tests, all C++ on a dev
  box; the input is `llvm::Module*`, which doesn't cross a C boundary cleanly). Keep the existing
  `(…, Diagnostics&/std::string&)` error convention.
- Inherited from CLAUDE.md, not reopened: emit Vulkan-flavored SPIR-V (explicit `Location`;
  `set`/`binding` faithfully from `air.location_index`, **no dedup**); **std140** UBO blocks;
  **separate** vertex & fragment modules; **no** `gl_Position` Y-flip; preserve `OpName`/decorations
  so `spirv-cross --reflect` yields the reflection sidecar.

## Architecture

### Source tree & build

Refactor so all logic compiles into a static lib that the CLI and tests link:

```
include/airlift/        # public headers (layered stages + facade)
  Metallib.h            #  bytes/path           -> std::vector<AirBlob>
  AirModule.h           #  blob/path            -> parsed llvm::Module (+ interface())
  Lift.h                #  llvm::Module&        -> SpirvModule {words, entryName, stage}
  Validate.h            #  words                -> ValidationResult  (in-process spvtools)
  Diagnostics.h         #  shared diagnostic accumulator
  Airlift.h             #  one-shot facade: liftFile(path) -> vector<SpirvModule>
src/
  metallib/MetallibReader.{h,cpp}   # MTLB unwrap (port tools/extract_metallib.py)
  air/AirModule.{h,cpp}             # exists; add in-memory-buffer parse + interface()
  air/AirInterface.{h,cpp}          # NEW: decode !air.fragment/!air.vertex -> InterfaceModel
  spirv/SpirvBuilder.{h,cpp}        # NEW: id bound, type/const caches, sections, serialize
  spirv/TypeMapper.{h,cpp}          # NEW: llvm::Type*/arg_type_name -> SPIR-V type id
  spirv/IntrinsicTable.{h,cpp}      # NEW: air.* call -> core Op | GLSLstd450 ext-inst (Table 1)
  spirv/OpcodeTranslator.{h,cpp}    # NEW: per-LLVM-instruction transcription (Table 3)
  spirv/InterfaceLowering.{h,cpp}   # NEW: args -> globals + decorations + OpEntryPoint
  spirv/Structurizer.{h,cpp}        # NEW: LLVM CFG -> structured SPIR-V (DT/LoopInfo)
  spirv/Translator.{h,cpp}          # orchestrator backing Lift.h (replaces stub)
  main.cpp                          # thin CLI dispatcher over airlift_core
```

CMake: `add_library(airlift_core STATIC …)` (everything but `main.cpp`), `PUBLIC`-linking the LLVM
libs + `SPIRV-Tools-static`/`SPIRV-Tools-opt`/`SPIRV-Headers::SPIRV-Headers`; `airlift` exe links
`airlift_core`. **Add the LLVM `analysis` component** (for `DominatorTree`/`LoopInfo`) to
`llvm_map_components_to_libnames` in `CMakeLists.txt:22`.

### Library API (key types)

- `struct AirBlob { std::string name; std::vector<uint8_t> bitcode; };`
- `struct Diagnostics { … error()/warn()/hasError()/str(); };` (multi-message accumulator;
  supersedes single `std::string&` where the translator emits several diagnostics)
- `struct SpirvModule { std::vector<uint32_t> words; std::string entryName; enum {Fragment,Vertex} stage; };`
- `bool lift(llvm::Module&, const LiftOptions&, SpirvModule&, Diagnostics&);` — supersedes the
  current `translateToSpirv(…)`. One AIR module = one shader entry = one `.spv`.
- `ValidationResult validate(const std::vector<uint32_t>&);` — in-process `spvtools::SpirvTools::Validate`.
- `bool liftFile(path, opts, std::vector<SpirvModule>&, Diagnostics&);` — facade; accepts
  `.metallib` (multi-blob), `.air`, or `.ll`.

### CLI (thin shell, hand-rolled arg parsing — no `llvm::cl`)

| Command | Behavior |
|---|---|
| `inspect <file.air\|.ll>` | **unchanged** dump (module/triple/functions/`!air.*`/intrinsic counts) |
| `extract <file.metallib> [-o dir]` | container → `<name>.air` blobs (via `readMetallib`) |
| `lift <in> -o <out.spv>` | single shader → `.spv` (`<in>` = `.metallib` single-blob, `.air`, or `.ll`) |
| `batch <in-dir> -o <out-dir>` | every `*.metallib` → `<name>[.<entry>].spv` — **the gothic integration point** |

Shared flags: `-o`; `--validate` (in-process `validate()`, nonzero exit on fail); `--emit-asm`
(`spirv-dis`/`Disassemble` sidecar); `--reflect` (**shell out** to vendored `spirv-cross --reflect`
— do not reimplement). `batch` keeps going on per-shader failure and prints a summary.

## Translation engine design

- **TypeMapper.** `float`→`OpTypeFloat 32`; `i32`→`OpTypeInt 32 0` (signless; signedness on the op);
  `i1`→`OpTypeBool`; `<N x T>`→`OpTypeVector`. **Matrices:** AIR has no matrix type — `float4x4` is
  `{ [4 x <4 x float>] }` and bodies only GEP into individual columns. So emit `OpTypeMatrix`
  (ColMajor + MatrixStride 16 + Offset) **only for UBO members** (driven by the `"float4x4"` type
  string in `air.struct_type_info`); body values never need a matrix SSA type — the column GEP
  becomes an `OpAccessChain` to a `vec4` (remap the LLVM struct/array path to the SPIR-V
  member/column path). **std140 offsets: reuse `air.struct_type_info` verbatim** (authoritative
  `{offset,size,?,typeName,memberName}` tuples) — do not recompute. **Pointers by role, not just
  address space:** `addrspace(1)`→texture→`UniformConstant`; `addrspace(2)` + `air.buffer`→`Uniform`
  Block; `addrspace(2)` + `air.sampler`→`UniformConstant` `OpTypeSampler`. **Image types** parsed
  from `air.arg_type_name`: `texture2d<float, sample>`→`OpTypeImage … MS=0 Sampled=1` (combine with
  sampler via `OpSampledImage`); `texture2d_ms<float, read>`→`MS=1 Sampled=1`, fetched (no sampler).

- **Interface decoder (`AirInterface`).** Decode `!air.fragment`/`!air.vertex` into a typed
  `InterfaceModel` (per-arg `{argIndex, role, location/binding+set, interp, llvmType, argName,
  argTypeName, uboMembers, isRead/isSample, userIndex}`; plus return-struct-field outputs). Walk via
  `NamedMDNode`/`MDNode`/`MDString`/`mdconst::extract` with a state machine keyed on the last role
  string (e.g. `air.location_index` consumes the **next two** ints = binding, set; verified in
  `copy.frag.ll:62-65`). This one model drives global creation, decorations, the `OpEntryPoint`
  interface list, `OpName`, and the reflection sidecar. Builtins: fragment `air.position`→`Input
  FragCoord`; vertex `air.position`(out)→`Output Position`; `air.depth`→`Output FragDepth` +
  `DepthReplacing`; `air.vertex_id`→`Input VertexIndex`.

- **Intrinsic + opcode translation.** Recognize `air.*` by callee-name prefix (literal, not
  C++-mangled), strip `.fNN`/`.vNxfNN` suffix, dispatch via `IntrinsicTable`: sample→`OpSampledImage`
  + `OpImageSampleImplicitLod`; read/`_ms`→`OpImageFetch` (+`Sample`); queries→`OpImageQuerySizeLod`/
  `QuerySamples` (+`ImageQuery` cap); math→`OpExtInst GLSL.std.450` (`Pow`/`FClamp`/`FMax`/`Sin`/
  `InverseSqrt`/`FMix`/…); `dot`→`OpDot`; derivatives→`OpDPdx/DPdy/Fwidth`; `convert.*`→`OpConvert*`;
  `discard_fragment`→`OpKill` (or `OpDemoteToHelperInvocation` when a live phi reads from the discard
  block — see cutteranim). **Per-operand-type op selection:** in the corpus vec×scalar always appears
  post-splat as vec×vec, so emit plain `OpFMul`/`OpFAdd`/… on the operand types; introduce
  `OpVectorTimesScalar`/`OpMatrixTimes*` only if a body needs it (none do). Structural ops:
  `extractelement`/`insertelement`/`insertvalue`→`OpComposite*`; `shufflevector`→`OpVectorShuffle`
  (undef lanes `0xFFFFFFFF`); `getelementptr`→`OpAccessChain`; `load`→`OpLoad`; `select`→`OpSelect`;
  `fcmp`→`OpFOrd*`/`OpFUnord*`. **Args→globals (the structural transform):** Input vars `OpLoad`ed
  once at entry into the value-map; resources access-chained/sampled at use; `ret` stores SSA values
  into Output globals then `OpReturn`.

- **CFG structurizer (the risk) — use LLVM's own analyses, not a relooper.** Build
  `llvm::DominatorTree` + `llvm::LoopInfo` (+ `PostDominatorTree`). Selections: merge = post-dominator
  reconvergence; emit `OpSelectionMerge %merge None` before `OpBranchConditional`. Loops:
  `OpLoopMerge %exit %latch None` at the header; header phis → `OpPhi {preheader,latch}`. Handle the
  **shared loop-merge/selection-merge** case (selectionOutlines' `%33` is both) by structuring the
  zero-trip skip as an outer `OpSelectionMerge`, and inserting a **synthetic empty merge block** as a
  general fallback if `spirv-val` rejects a doubly-used merge. **Two-pass per function:** pass 1
  pre-allocates an id for every instruction and block label; pass 2 emits in reverse-post-order, so
  forward branches and loop phis are never a back-reference problem. `phi`→`OpPhi` placed at block
  top, predecessor blocks mapped to SPIR-V (or synthetic) label ids.

## Milestones (each = one sub-phase planning session; each testable via `tests/run_golden.sh`)

Acceptance per milestone, in increasing strength:
1. **`spirv-val` passes** on airlift's `.spv` (validity).
2. **Reflection match** — `spirv-cross --reflect` JSON of airlift's `.spv` equals that of the
   ground-truth Vulkan `.spv` (entry point, I/O `Location`s, resource `set`/`binding`, types, UBO
   layout). This is the **primary structural oracle** for the args→globals transform; robust to the
   id-numbering / instruction-order differences between glslang and airlift.
3. **GLSL semantic match** — `spirv-cross --version 310 --es` output matches
   `~/darling/ports/gothic/shaders_gles/<name>.glsl` (the body/semantics; reviewed/normalized, not
   byte-exact since variable names differ).

**Oracle coverage caveat (117 vs 114):** the 3 `selectionOutlines{,_MSAA}.frag` + `selectionOutlines.vert`
are **Mac-only** — absent from the Vulkan build, so they have **no `.spv`/GLSL oracle**. They get
criterion (1) + manual structural review only. M7 scores them separately.

- **M1 — C++ metallib reader. ✅ DONE (commits `6ae86eb` foundation, `c524883` M1).** Ported
  `tools/extract_metallib.py` → `MetallibReader.cpp` (MTLB walk: magic, dir@0x18, payloads@0x48,
  NAME/MDSZ/ENDT TLV); added in-memory `AirModule::parseBuffer`; wired `extract` + `inspect`
  on `.metallib`. Foundation done alongside: `airlift_core` static lib, `include/airlift/` public
  headers, LLVM `analysis` component. *Exit met:* `tests/check_extract.sh` → 117/117 byte-identical
  to Python; `inspect` on `.metallib` matches the extracted `.air` dump.
- **M2 — Straight-line fragment end-to-end (`copy.frag`, 1 block, 0 phi). ✅ DONE.** The minimal
  spine: `SpirvBuilder` (id alloc + section buffers + type/const dedup + serialize), `TypeMapper`
  (scalar/vec/one UBO/image/sampler), `AirInterface` decoder, `InterfaceLowering` (args→globals),
  `IntrinsicTable` (`sample_texture_2d`→`OpImageSampleImplicitLod`, `fast_pow`→ext `Pow`), and the
  straight-line body walk in `Translator.cpp` backing the new `lift()` (`include/airlift/Lift.h`);
  plus `Diagnostics.h`, `Validate.h` + `--validate`. Texture-sample trailing operands resolved to
  plain `OpImageSampleImplicitLod` (no optional image operands). *Exit met:* `spirv-val` passes;
  `spirv-cross --version 310 --es` body matches `copy.frag.glsl` (uv y-flip, per-channel pow by
  `gamma.x`, alpha=1, combined `sampler2D`, std140 UBO); UBO+texture+sampler + varying + render
  target all present. **Note:** the render-target metadata entry is *role-leading* (no arg-index
  int) unlike inputs — `AirInterface::decodeEntry` locates the role by scanning, not by position.
  Still-open (per the plan's open items, hard gate is val+body not these integers): varying
  `Location` numbering (we emit the TEXCOORD/user index → 0; oracle has 1) and set/binding field
  order — both to be reconciled against the oracle `.spv` reflection in M3/M7.
- **M3 — Straight-line vertex (`copy.vert`, matrices). ✅ DONE.** Vertex stage end-to-end:
  `AirInterface` now classifies entries by *role position* (role-leading ⇒ output) so vertex
  `air.position`/`air.vertex_output` lower to a `BuiltIn Position` output + a varying; `TypeMapper`
  parses `floatCxR` → `OpTypeMatrix` and decorates matrix UBO members `ColMajor`+`MatrixStride 16`;
  the GEP handler became a type-walking access-chain builder that makes the `metal::matrix` wrapper
  struct transparent (matrix indexed by one column) and emits 32-bit indices; added
  `shufflevector`→`OpVectorShuffle`; `lift()` branches Fragment/Vertex execution model.
  *Exit met:* `spirv-val` passes; `spirv-cross --reflect` matches the oracle (inputs `pos`@0/`uv`@1,
  varying out `uv`@1, UBO `mat4@0`/`mat4@64`/`vec4@128`, `matrix_stride 16`); GLSL interface is
  identical to `copy.vert.glsl`, `gl_Position` with **no** Y-flip, `uv` passthrough — the body is a
  faithful transcription of Metal's already-optimized column-splat expansion of `proj·view·pos`
  (semantically equal to the golden's `wvp = proj*view; wvp*pos`). **Resolved policies (vs M2's open
  items):** (1) **varying Location = I/O struct field index** (vertex-output list order /
  fragment-input arg index), *not* the `user(TEXCOORD)` index — this also moved `copy.frag`'s `uv`
  input from Location 0→1, matching its oracle and linking the two stages. (2) **set/binding are not
  matched to the oracle**: emit `DescriptorSet 0`, `Binding = air.location_index[0]` (the second int
  is a Metal arg-tier count, not a Vulkan set); gothic remaps at runtime, so the absolute numbers are
  not a gate.
- **M4 — Intrinsic/conversion breadth (no new control flow). ✅ DONE.** Widened Table 1 across the
  **35 truly single-block** shaders (0 `phi`, 0 `br`) — re-enumerated from the corpus during M4
  planning. Added two `IntrinsicAction` kinds: `CoreOp` (a core op taking the call args verbatim)
  and `ImageQuery`. **Reachable + golden-verified:** `dot`→`OpDot`, `fwidth`→`OpFwidth`,
  `mix`→ext `FMix`, `fast_clamp`→ext `FClamp`, `fast_floor`→ext `Floor`,
  `convert.f.f32.u.i32`→`OpConvertUToF`, `get_width/height_texture_2d`→`OpImageQuerySizeLod`+
  `OpCompositeExtract` (+ idempotent `ImageQuery` cap), `sample_texture_cube`→`OpImageSampleImplicitLod`
  on a **Cube** `OpTypeImage`. **Free siblings on the same proven paths** (implemented +
  `spirv-val`-clean now; end-to-end golden coverage deferred to M5–M7 since they live only in
  CFG shaders): `fast_fmax`→`FMax`, `fast_sin`→`Sin`, `fast_rsqrt`→`InverseSqrt`, `fast_fabs`→`FAbs`,
  `sign`→`FSign`; `fast_fmod`→`OpFMod`, `dfdx/dfdy`→`OpDPdx/OpDPdy`; all `convert.*` directions
  (`OpConvertUToF/SToF/FToU/FToS`, parsed from the `convert.<to>.<toty>.<from>.<fromty>` name).
  Confirmed during planning that the M2/M3 `BodyWalker` already covers **every** LLVM body opcode in
  all 35 (no body-walker or new-opcode work needed). `addCapability` made idempotent.
  *Exit met:* all **35 single-block shaders validate**; primary golden targets match their
  `shaders_gles` golden (reviewed/normalized) — `copy_PIXEL_UPSCALER.frag` (query+convert+fwidth+
  floor+clamp), `copy_CONVERT_HDR.frag` (`dot`+`mix`; `lerp`==`mix`, dot vectors exact,
  `gamma.y*0.0125`==`/80`), `skybox.frag` (→`samplerCube`), `ui_SDF.frag`, `gradient.frag`;
  `copy.{frag,vert}` regression unchanged. **Deliberately out of M4** (new untested machinery, no
  single-block shader — owned by M6): `read_texture_2d`/`_ms` (`OpImageFetch`) and MS image queries
  / `get_num_samples` (`OpImageQuerySamples` + multisample image type). `discard` is M5.
- **M5 — Discard + simple diamonds (`cutteranim_PALETTE.frag`, 5 blocks, 1 phi). ✅ DONE (commit
  `e0f8390`).** Selection structurizer (`BodyWalker` refactored to multi-block RPO emission with
  two-pass id pre-allocation + `PostDominatorTree` merges), `OpSelectionMerge`/`OpBranchConditional`/
  `OpPhi`, full fcmp predicate map, boolean-`select` lowering, `constBool`. **Discard decision settled:
  `discard_fragment` → `OpKill`, always** (not Kill-vs-Demote — GLSL ES 3.10 has no demote; matches
  golden's plain `discard`; killed blocks drop their merge-phi edge). `cutteranim_PALETTE` validates +
  structurally matches (leaf diverges — documented Mac/Linux source difference); a clean diamond
  (`copy_USE_ALPHA.frag`) leaf-matches. Corpus 35 → 83 validating.
- **M6 — Full structurizer with a loop. ✅ DONE (commits `ce5133f`, `66e1ccf`, `64014bf`, `5079c87`,
  `bfe82bf`).** Shared-merge normalization (synthetic merge block + phi-split via `DominatorTree`);
  `OpSwitch` + `gl_VertexID` builtin (the 3 fullscreen-triangle vertex shaders); `OpImageFetch`
  (`read_texture_2d`/`_ms` with Lod/Sample), `OpImageQuerySamples`, MS `OpImageQuerySize` (no Lod), MS
  image type (`MS=1`); integer `add`/`sub`/`mul` + full `icmp`; `gl_FragDepth` output + `DepthReplacing`.
  **`LoopInfo`-driven loops** (`processLoops`): the corpus do-while (`selectionOutlines_MSAA.frag`)
  whose LLVM header also begins a selection and whose single exit is shared with an enclosing
  selection's merge — resolved by splicing a synthetic loop **header** (carries the relocated loop
  phis + `OpLoopMerge`) and a synthetic loop **merge** (so the loop nests inside the selection). An
  in-loop selection merging at the continue target is routed through the synthetic-merge machinery.
  `selectionOutlines_MSAA` validates + reviewed (Mac-only, no oracle; note: SPIRV-Cross can't take it
  to GLSL ES because `textureSamples()` is absent from the ES profile — a downstream ES limit, not an
  airlift defect). Corpus → 117/117 validating.
- **M7 — Full-corpus sweep + scoreboard. ✅ DONE.** `tests/sweep.py` (Python, not a shell loop, per
  the harness quirk) grades all 117 against three gates using the extracted oracle
  (`tests/oracle/spirv/`, gitignored). **Results: val 117/117; reflect 114/114** (every oracle-backed
  shader's interface matches the Vulkan oracle — entry stage, I/O `(type,location)` sets, UBO layout,
  resource counts — modulo UBOs the Mac AIR strips because they're cross-stage-shared-but-unused, so
  ours ⊆ oracle); **GLSL 48/114 exact** semantic-call match. The 66 GLSL "diffs" were triaged and are
  **not** airlift defects: (a) Apple's metal compiler pre-expands intrinsics that glslang preserves
  (`smoothstep`→`clamp`+Hermite, one `vec3 mix`→3 scalar mixes), and (b) documented Mac/Linux *source*
  divergences (cutteranim `_PALETTE`: Mac `g_paletteData`-sample vs Linux `texelFetch`/`textureSize`).
  Both ends compute identical results. The 3 Mac-only shaders validate + reviewed.

**Sequencing:** M1 ∥ M2 (independent). M2 establishes the spine M3–M6 extend. M4 is breadth-only,
interleavable. **M5 → M6.** M7 depends on all. **All milestones complete.**

## Verification

**Ground-truth SPIR-V oracle (one-time setup).** Extract the 114 Vulkan `.spv` from the pak into a
local, **gitignored** dir (game data — never committed), e.g.:
```
python3 ~/darling/ports/gothic/tools/ycd_extract_shaders.py \
    ~/darling/games/mina/mina-linux/data/shaders.pak.yc  tests/oracle/spirv/
```
`run_golden.sh` auto-extracts on first run if the dir is missing. Names map 1:1 onto the `.metallib`
corpus (`<base>.<stage>.spv`).

**Per-shader pipeline** (`tests/run_golden.sh <name>`, all via vendored CLIs):
1. `extract_metallib.py` → `.air`; `airlift lift` → airlift `.spv`.
2. `spirv-val` airlift's `.spv` (validity).
3. **Reflection diff (primary structural oracle):** `spirv-cross --reflect` on *both* airlift's `.spv`
   and the oracle `.spv`; diff the JSON (entry point, I/O locations, set/binding, types, UBO layout).
   Robust to glslang-vs-airlift id/order differences — this is the strongest signal for the
   args→globals transform being correct.
4. **GLSL semantic diff:** `spirv-cross --version 310 --es` on airlift's `.spv`, diff vs
   `shaders_gles/<name>.glsl` (reviewed/normalized).
5. Optional spot-check: normalized `spirv-dis` of both `.spv` for a hand-picked shader.

In-process `--validate` (`spvtools::Validate`) gives fast dev feedback; the harness shells to the
real `spirv-val`/`spirv-cross` binaries gothic uses (same pinned SDK, so they agree). M7's scoreboard
over the 114 oracle-backed shaders (+ the 3 Mac-only by val+review) is the corpus-wide acceptance gate.

## Risks / open questions

- **CFG structurizer** is the one genuine risk; de-risked by reducible-only corpus + LLVM
  `DominatorTree`/`LoopInfo` + two-pass id pre-alloc + synthetic-merge fallback. Prototype against
  `selectionOutlines_MSAA.frag.ll` early (M6 design).
- **`air.sample_texture_2d` trailing operands** (the `i1, <2 x i32>, i1, float, i32` tail) — exact
  bias/offset/lod/cmp semantics resolved empirically in M2 against `copy.frag.glsl`.
- **Combined-image-sampler lowering** (separate AIR texture+sampler → `OpSampledImage` → SPIRV-Cross
  folds to one GLSL sampler) — confirm via GLSL diff in M2; MS-fetch variant in M6.
- **3 Mac-only shaders have no oracle** (`selectionOutlines{,_MSAA}.frag`, `selectionOutlines.vert`).
  `selectionOutlines_MSAA.frag` is the richest CFG case so it stays the structurizer stress test, but
  diff-based acceptance for the loop/CFG capability must use an oracle-backed shader from the 114.

## Critical files

- `docs/PLAN.md` (this) · `CMakeLists.txt` (airlift_core lib + `analysis` component)
- `src/main.cpp` (thin dispatcher; `extract`/`batch` + flags)
- `src/metallib/MetallibReader.cpp` (M1) · `src/air/AirInterface.{h,cpp}` (new, M2/M3)
- `src/spirv/SpirvBuilder.{h,cpp}` (new, M2) · `src/spirv/TypeMapper.{h,cpp}` (new, M2/M3)
- `src/spirv/Structurizer.{h,cpp}` (new, M5/M6) · `src/spirv/Translator.cpp` (orchestrator, M2)
- `tests/run_golden.sh` (extend: oracle extraction + reflection diff + M7 sweep) · spec: `docs/air-mapping.md`
- Oracle: `~/darling/games/mina/mina-linux/data/shaders.pak.yc` +
  `~/darling/ports/gothic/tools/ycd_extract_shaders.py` → `tests/oracle/spirv/` (gitignored)
