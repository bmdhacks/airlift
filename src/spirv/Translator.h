#pragma once
// Translator — the core AIR(LLVM IR) -> SPIR-V transcription.
//
// NOT YET IMPLEMENTED. This is the heart of airlift. It must:
//   1. lower the entry function's args -> SPIR-V global interface variables,
//      using !air.fragment/!air.vertex metadata (docs/air-mapping.md Table 2);
//   2. transcribe the SSA body opcode-by-opcode (Table 3);
//   3. map air.* intrinsic calls to SPIR-V ops / GLSL.std.450 ext-insts (Table 1);
//   4. reconstruct structured control flow from the LLVM CFG (the hard part).
// Output dialect: Vulkan-flavored SPIR-V (explicit Location, set/binding, std140).
#include <cstdint>
#include <string>
#include <vector>

namespace llvm {
class Module;
}

namespace airlift {

// On success, fills `spirvOut` with SPIR-V words and returns true.
bool translateToSpirv(llvm::Module &air, std::vector<uint32_t> &spirvOut,
                      std::string &error);

} // namespace airlift
