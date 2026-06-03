# AIR → SPIR-V mapping spec

This is **the project spec**. airlift is an IR transcriber; once the three tables below
are complete, translation is mechanical. The left columns are *enumerated from the real
117-shader Mina corpus* (counts = occurrences across the corpus). The SPIR-V columns are
the work — fill / verify them as you implement.

> Regenerate the enumeration any time:
> ```bash
> # for each metallib: extract AIR, llvm-dis, then aggregate:
> grep -rhoE '@air\.[A-Za-z0-9_.]+' <air_ll_dir> | sort | uniq -c | sort -rn   # intrinsics
> grep -rhoE '"air\.[A-Za-z0-9_]+"'  <air_ll_dir> | sort | uniq -c | sort -rn   # metadata roles
> ```

Corpus shape: **96 fragment + 21 vertex = 117. No compute/kernel.**

---

## Table 1 — air.* intrinsics → SPIR-V

Most are 1:1 with the `GLSL.std.450` extended instruction set (import the ext-inst set,
emit `OpExtInst`). Texture ops map to core image instructions. `fast_*` are just the
fast-math variants of standard math (fast-math is enabled module-wide via
`air.compile.fast_math_enable`).

**Status (after M7 — all milestones complete):** **every row in this table is implemented and
`spirv-val`-clean across the whole 117-shader corpus.** `discard_fragment` → `OpKill` always (landed
M5; GLSL ES 3.10 has no demote). `read_texture_2d`/`_ms` → `OpImageFetch` (+ `Lod`/`Sample`), the MS
image queries → `OpImageQuerySize` (no Lod), and `get_num_samples_*_ms` → `OpImageQuerySamples` with a
multisample image type (`MS=1`) all landed M6. The full-corpus sweep (`tests/sweep.py`) confirms:
val 117/117; reflection-match 114/114 oracle-backed shaders (interface matches the Vulkan oracle).

| AIR intrinsic | uses | SPIR-V (proposed) | notes |
|---|---:|---|---|
| `air.sample_texture_2d.v4f32` | 258 | `OpImageSampleImplicitLod` | combined via `OpSampledImage(image, sampler)`; args carry coord, offset, bias, lod |
| `air.discard_fragment` | 249 | `OpKill` | alpha-test / CLIP variants; **always OpKill** (ES 3.10 has no demote) |
| `air.dot.v3f32` | 65 | `OpDot` | |
| `air.fast_fmax.f32` | 48 | ext `FMax` | |
| `air.fast_clamp.f32` | 42 | ext `FClamp` | |
| `air.fast_pow.v3f32` | 40 | ext `Pow` | per-component |
| `air.mix.f32` | 32 | ext `FMix` | |
| `air.fast_floor.f32` | 26 | ext `Floor` | |
| `air.mix.v3f32` | 24 | ext `FMix` | |
| `air.dfdy.f32` | 24 | `OpDPdy` | needs `DerivativeControl`? no — base is fine |
| `air.dfdx.f32` | 24 | `OpDPdx` | |
| `air.convert.f.f32.u.i32` | 24 | `OpConvertUToF` | naming: `convert.<to>.<toty>.<from>.<fromty>` |
| `air.fast_sin.f32` | 20 | ext `Sin` | |
| `air.read_texture_2d.v4f32` | 19 | `OpImageFetch` | texelFetch (no sampler) |
| `air.read_texture_2d_ms.v4f32` | 19 | `OpImageFetch` (+ `Sample` operand) | multisample fetch |
| `air.get_width_texture_2d` | 18 | `OpImageQuerySizeLod` (.x) | needs `ImageQuery` cap |
| `air.get_height_texture_2d` | 18 | `OpImageQuerySizeLod` (.y) | |
| `air.fast_fmod.f32` | 18 | `OpFMod` (or ext) | check x vs std fmod semantics |
| `air.fwidth.v2f32` | 16 | `OpFwidth` | |
| `air.fast_pow.f32` | 16 | ext `Pow` | |
| `air.fast_floor.v2f32` | 16 | ext `Floor` | |
| `air.fast_clamp.v2f32` | 16 | ext `FClamp` | |
| `air.fast_fabs.f32` | 14 | ext `FAbs` | |
| `air.sign.f32` | 12 | ext `FSign` | |
| `air.convert.s.v2i32.f.v2f32` | 4 | `OpConvertFToS` | float2→int2 |
| `air.convert.f.v2f32.s.v2i32` | 4 | `OpConvertSToF` | int2→float2 |
| `air.fast_rsqrt.f32` | 3 | ext `InverseSqrt` | |
| `air.sample_texture_cube.v4f32` | 2 | `OpImageSampleImplicitLod` | cube image type |
| `air.mix.v4f32` | 2 | ext `FMix` | |
| `air.get_width_texture_2d_ms` | 2 | `OpImageQuerySizeLod`/`OpImageQuerySize` | MS images: `OpImageQuerySamples` for count |
| `air.get_num_samples_texture_2d_ms` | 2 | `OpImageQuerySamples` | |
| `air.get_height_texture_2d_ms` | 2 | image query | |
| `air.fwidth.f32` | 2 | `OpFwidth` | |
| `air.convert.f.f32.s.i32` | 2 | `OpConvertSToF` | |

**Open questions:** exact arg order/semantics of `air.sample_texture_2d` (the trailing
`i1, <2 x i32>, i1, float, i32` operands — bias/offset/lod/cmp). Decode one with
`llvm-dis` and cross-check against the matching `shaders_gles/*.glsl` texture call.

---

## Table 2 — !air.* metadata roles → SPIR-V interface

The interface model lives entirely in `!air.fragment` / `!air.vertex` named metadata,
which lists each function arg's role, type, name, and location. This drives the
**args → global interface variables** lowering.

| AIR role | uses | SPIR-V (proposed) |
|---|---:|---|
| `air.fragment_input` (`user(TEXCOORDn)`) | 221 | `Input` var, `Location n` (n from the user index) |
| `air.location_index` | 458 | the `Location` (varyings) / `Binding` (resources) value |
| `air.center` / `air.perspective` / `air.no_perspective` | 317/221/96 | interpolation decorations (`Centroid`?, default, `NoPerspective`) |
| `air.texture` | 144 | `OpTypeImage` (sampled=1) global in `UniformConstant`, `Binding` |
| `air.sampler` | 144 | `OpTypeSampler` global in `UniformConstant`, `Binding` |
| `air.sample` / `air.read` | 142/120 | access hint: sampled image vs storage/fetch |
| `air.buffer` (+ `air.struct_type_info`, `air.buffer_size`, `air.arg_type_size/align`) | 118 | `Uniform` block (`Block`-decorated struct), `DescriptorSet`/`Binding`, member `Offset` (std140) |
| `air.position` | 117 | frag: `BuiltIn FragCoord` (Input); vert output: `BuiltIn Position` |
| `air.render_target` | 96 | `Output` var, `Location` (the render-target index) |
| `air.vertex_input` | 52 | `Input` var, `Location` (vertex attribute) |
| `air.vertex_output` | 42 | `Output` var, `Location` (varying to fragment) |
| `air.depth` / `air.depth_qualifier` | 4/4 | `BuiltIn FragDepth` (Output) + depth-replacing exec mode |
| `air.vertex_id` | 3 | `BuiltIn VertexIndex` (Input) |
| `air.any` | 4 | (investigate — likely "any" access qualifier on a resource) |
| `air.arg_name` / `air.arg_type_name` | 941/941 | not SPIR-V semantics; keep for `OpName` + reflection sidecar |

**Binding policy:** derive `set`/`binding` from `air.location_index` faithfully; gothic's
runtime remaps to GL slots via reflection JSON (do NOT dedup/collapse here).

---

## Table 3 — LLVM body opcodes → SPIR-V

Standard SSA. The only non-trivial one is `phi` (→ structured control flow).

| LLVM opcode | uses | SPIR-V |
|---|---:|---|
| `fmul` | 1075 | `OpFMul` / `OpVectorTimesScalar` / `OpMatrixTimes*` (pick by operand types!) |
| `shufflevector` | 889 | `OpVectorShuffle` (swizzles) |
| `extractelement` | 725 | `OpCompositeExtract` / `OpVectorExtractDynamic` |
| `fadd` | 659 | `OpFAdd` |
| `load` | 376 | `OpLoad` |
| `getelementptr` | 376 | `OpAccessChain` |
| `fcmp` | 337 | `OpFOrd*`/`OpFUnord*` |
| `insertelement` | 291 | `OpCompositeInsert` / `OpVectorInsertDynamic` |
| `insertvalue` | 163 | `OpCompositeInsert` (struct return assembly) |
| `select` | 99 | `OpSelect` |
| `fsub` | 89 | `OpFSub` |
| `phi` | 73 | `OpPhi` — requires structured CFG (`OpSelectionMerge`/`OpLoopMerge`) |
| `fdiv` | 50 | `OpFDiv` |
| `add` | 17 | `OpIAdd` |
| `icmp` | 2 | `OpIEqual` / `OpS*`/`OpU*` |

Plus terminators/calls not shown: `ret` → `OpReturn(Value)` (struct returns stored field-by-field
to render-target / `gl_Position` / `gl_FragDepth` outputs); `call @air.*` → Table 1; `br`/cond-`br`
→ `OpBranch`/`OpBranchConditional` (preceded by `OpSelectionMerge`/`OpLoopMerge`); `switch` →
`OpSelectionMerge` + `OpSwitch` (fullscreen-triangle vertex shaders). **All implemented and corpus-
clean as of M7** — including the loop structurizer (`OpLoopMerge` via synthetic header/merge blocks)
and shared-merge normalization. `add`/`sub`/`mul` → `OpIAdd`/`OpISub`/`OpIMul`; `icmp` full predicate
set; `mul`/`sub` appear in the MS loop shader.

**Type-selection caveat:** SPIR-V requires the *right* opcode per operand type (e.g.
`fmul` of vec×scalar is `OpVectorTimesScalar`, not `OpFMul`). LLVM's typed IR gives you
the operand types directly — use them.
