# airlift

**Lift Apple Metal AIR bitcode to SPIR-V.**

`airlift` extracts the AIR (Apple's LLVM-bitcode shader IR) from compiled `.metallib`
files and translates it to [SPIR-V](https://www.khronos.org/spir/). From there,
[SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) produces GLSL ES — so Metal
shaders from Mac-only games can run on an OpenGL ES backend.

```
.metallib ──[airlift]──▶ SPIR-V ──[SPIRV-Cross]──▶ GLSL ES 3.10
```

It exists to give [Darling](https://www.darlinghq.org/)'s Gothic engine port a way to
translate shaders for titles that ship only a Metal build (no Vulkan/SPIR-V to harvest).

## Status

Early. `airlift inspect <file.air|.ll>` works (dumps the AIR module + `air.*` interface
metadata). The `lift` translation is under construction.

## Why it's tractable

AIR is already optimized, type-resolved, SSA LLVM IR — a near-sibling of SPIR-V. So
airlift is an **IR transcriber**, not a compiler: a few small mapping tables plus a
structural lowering of Metal's argument-based shader I/O into SPIR-V interface variables.
The full intrinsic/metadata surface (from a real 117-shader corpus) is enumerated in
[`docs/air-mapping.md`](docs/air-mapping.md).

## Build

Requires LLVM 20 (dev libs), CMake, Ninja.

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/airlift inspect docs/examples/copy.frag.ll
```

## Layout

See [`CLAUDE.md`](CLAUDE.md) for the full project guide, key data locations, design
decisions, and the validation strategy. Technical detail lives under [`docs/`](docs/).

## Credits

The `.metallib` container format and AIR bitcode were reverse-engineered by the
community — see [`docs/references.md`](docs/references.md). The Python extractor is an
independent reimplementation based on
[zhuowei/MetalShaderTools](https://github.com/zhuowei/MetalShaderTools) (MIT).

## License

TBD.
