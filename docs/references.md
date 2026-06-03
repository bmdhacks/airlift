# References

## metallib container & AIR (reverse-engineered; no official Apple spec)

- **zhuowei/MetalShaderTools** — bitcode side + `unmetallib.py` extractor (MIT).
  https://github.com/zhuowei/MetalShaderTools — see also `metallib_notes.txt` there.
- **worthdoingbadly.com — "Compile Metal shader Bitcode"** (Zhuowei Zhang) — the definitive
  write-up on AIR/bitcode. https://worthdoingbadly.com/metalbitcode/
- **YuAo/MetalLibraryArchive** — most complete RE of the MTLB container + web viewer.
  https://github.com/YuAo/MetalLibraryArchive
- **pducks32/mtl-info**, **dortania/MetallibSupportPkg** — more tooling.
- **Apple Developer Forums #43080** — "Format of compiled metallib" (Apple: private/unsupported).
  https://developer.apple.com/forums/thread/43080
- **LLVM RFC: Apple Metal/AIR backend target** — signal that AIR ≠ stock LLVM IR.
  https://discourse.llvm.org/t/rfc-add-an-apple-metal-air-backend-target/90936

### MTLB container format (essentials)

```
0x00  char[4]  "MTLB"
0x10  u32      file size
0x18  u32      offset of directory (contents) table
0x48  u32      offset of first bitcode payload (payloads concatenated)

directory @ dir_off:
  u32 num_entries
  per entry: u32 entry_size, then tagged fields until "ENDT" (no length):
    "NAME" u16 len, char[len]   (null-terminated function name)
    "MDSZ" u16 len, u32/u64     (size of this entry's bitcode blob)
```

Payload is **LLVM bitcode** (`BC\xC0\xDE`); stock LLVM 20 `llvm-dis` reads this corpus's
AIR (`metalfe-32023.101`). Target triple `air64-apple-macosx*`.

## SPIR-V

- SPIR-V spec & `GLSL.std.450` ext-inst spec — https://registry.khronos.org/SPIR-V/
- SPIRV-Tools (builder, `spirv-val`, `spirv-opt`) — https://github.com/KhronosGroup/SPIRV-Tools
- SPIRV-Headers (enums) — https://github.com/KhronosGroup/SPIRV-Headers

## SPIRV-Cross (the reused SPIR-V→GLSL-ES half)

- https://github.com/KhronosGroup/SPIRV-Cross — prebuilt locally at
  `~/darling/vendor/SPIRV-Cross/build/` (CLI + static libs + `spirv_cross_c.h`).

## LLVM

- LLVM 20 C++ API: `llvm/IR/Module.h`, `llvm/Bitcode/BitcodeReader.h`,
  `llvm/IRReader/IRReader.h`, metadata via `llvm/IR/Metadata.h` + `Module::getNamedMetadata`.
