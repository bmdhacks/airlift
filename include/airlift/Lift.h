#pragma once
// Lift — the public AIR(llvm::Module) -> SPIR-V entry point.
//
// One AIR module = one shader entry = one SPIR-V module. `lift()` decodes the
// !air.fragment/!air.vertex interface, lowers the entry function's arguments to
// SPIR-V global interface variables, and transcribes the SSA body opcode by
// opcode (see docs/air-mapping.md). Output dialect: Vulkan-flavored SPIR-V 1.0
// (explicit Location, set/binding, std140) — SPIRV-Cross finishes to GLSL ES.
//
// Supersedes the old translateToSpirv(): SpirvModule carries the entry name and
// stage alongside the words, and errors flow through Diagnostics.
#include <cstdint>
#include <string>
#include <vector>

#include "airlift/Diagnostics.h"

namespace llvm {
class Module;
}

namespace airlift {

struct SpirvModule {
  std::vector<uint32_t> words;
  std::string entryName; // SPIR-V OpEntryPoint name (always "main")
  enum Stage { Fragment, Vertex } stage = Fragment;
};

struct LiftOptions {
  // Reserved for per-lift knobs (M2 has none). Validation is a separate step
  // (see Validate.h); the CLI's --validate calls it after lift().
};

// Translate one parsed AIR module into a SPIR-V module. Returns true on success;
// on failure `diag.hasError()` is set and the message(s) are in `diag`.
bool lift(llvm::Module &air, const LiftOptions &opts, SpirvModule &out,
          Diagnostics &diag);

} // namespace airlift
