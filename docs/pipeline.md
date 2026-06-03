# Pipeline & integration

## End-to-end

```
                         ┌──────────────────────── airlift (this repo) ───────────────────────┐
.metallib  ──unwrap──▶  AIR bitcode  ──LLVM parse──▶  Module + !air.* meta  ──translate──▶  .spv
   (MTLB)   (src/       (LLVM IR,      (src/air:        (interface model +     (src/spirv:
            metallib)    air64 triple)  metadata model)  SSA body)             tables + CFG)
                         └────────────────────────────────────────────────────────────────────┘
                                                                                     │
                                                          spirv-val (validate) ◀─────┤
                                                                                     ▼
                                          spirv-cross --version 310 --es  ──▶  GLSL ES 3.10
                                                                                     ▼
                                          gothic build_shaders.py hardening + runtime
```

airlift produces the `.spv` that `~/darling/ports/gothic/tools/build_shaders.py` already
knows how to consume (it accepts a directory of `.spv`). **Nothing downstream changes.**

## The structural transform (the heart of `lift`)

Metal/AIR expresses a shader as a function whose **arguments are the I/O and resources**,
with meaning attached by `!air.fragment` / `!air.vertex` metadata. SPIR-V expresses the
same shader as **global interface variables** referenced by an `OpEntryPoint`, with the
function reading/writing them. Example (`copy.frag`, see `docs/examples/copy.frag.ll`):

```
define <{<4 x float>}> @fragmentMain(
    <4 x float> %0,                 ; !air.position           → Input  BuiltIn FragCoord
    <2 x float> %1,                 ; !air.fragment_input uv  → Input  Location 0
    ptr addrspace(2) %2,            ; !air.buffer Cbuffer_1   → Uniform block, set/binding
    ptr addrspace(1) %3,            ; !air.texture g_tex_view → UniformConstant image, binding
    ptr addrspace(2) %4)            ; !air.sampler g_sampler  → UniformConstant sampler, binding
  ...
  ret <{<4 x float>}> %22           ; !air.render_target 0    → Output Location 0
```

becomes a SPIR-V module that declares those as globals, lists the Input/Output ones in
`OpEntryPoint Fragment %main "main" %inUV %fragCoord %outColor`, and rewrites arg uses as
loads/stores of the globals.

## Address spaces (observed in the corpus)

- `addrspace(1)` — textures (device/read resources)
- `addrspace(2)` — constant buffers + samplers
- (default) — function-local / values

Confirm the full set as you implement; map to SPIR-V storage classes accordingly.

## Conventions enforced downstream (so airlift must NOT do them)

- **gl_Position Y-flip**: appended by gothic's runtime (`gl_program.cpp`). Don't emit it.
- **Binding remap**: gothic remaps `(set,binding)` → GL slots via reflection JSON. Emit
  faithful set/binding; don't dedup.
- **ES 3.10 (not 3.00)**: vertex & fragment are *separate* modules linked by `Location`;
  3.00's name-based varying linking would collide (`OUT_*`/`IN_*`). This is a spirv-cross
  invocation detail, but airlift must emit explicit, matching `Location`s across stages.

## Reflection sidecar

gothic reads a `.refl.json` per shader (samplers/UBOs + bindings) to drive runtime binding.
`spirv-cross --reflect` can produce it from airlift's `.spv` — so we get it for free as long
as our SPIR-V carries correct names (`OpName`) and decorations. Keep `air.arg_name` around
for this.
