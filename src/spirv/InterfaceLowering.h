#pragma once
// InterfaceLowering — the structural transform: AIR passes shader I/O as
// function arguments; SPIR-V uses global interface variables + decorations.
// This turns an InterfaceModel into global OpVariables (with Location /
// set+binding / Block decorations) and hands the body walk a map from each
// llvm::Argument to its global, plus the OpEntryPoint interface id list.
#include <cstdint>
#include <string>
#include <vector>

namespace llvm {
class Argument;
}

namespace airlift {

class SpirvBuilder;
class TypeMapper;
class Diagnostics;
struct InterfaceModel;

// One lowered argument: how the body resolves uses of this LLVM arg.
struct LoweredArg {
  // Combined = a texture+sampler fused into one OpTypeSampledImage global (the
  // gothic runtime binds samplers by the combined `sampler2D` reflection name,
  // so we emit combined, not Vulkan-style separate image+sampler). BOTH the
  // texture and the sampler llvm::Argument map to the same Combined entry.
  enum Kind { Input, Buffer, Texture, Sampler, Combined } kind = Input;
  unsigned argIndex = 0;
  const llvm::Argument *arg = nullptr;
  uint32_t varId = 0;
  // Input: SSA value type; Buffer: struct type; Texture: image type;
  // Sampler: sampler type; Combined: the OpTypeSampledImage type.
  uint32_t pointeeType = 0;
  // Combined only: the underlying OpTypeImage (for OpImage-extract on a
  // texelFetch / get_width path that targets a combined sampled image).
  uint32_t imageType = 0;
  // Combined only: the GLSL sampler name with the `_view` suffix stripped
  // (e.g. "g_pal") — drives the palette texelFetch peephole + diagnostics.
  std::string baseName;
};

struct LoweredOutput {
  unsigned rtIndex = 0;
  uint32_t varId = 0;
  uint32_t valueType = 0; // e.g. vec4
};

struct LoweredInterface {
  std::vector<LoweredArg> args;
  std::vector<LoweredOutput> outputs;
  std::vector<uint32_t> interfaceIds; // Input/Output vars for OpEntryPoint (1.0)
  bool depthReplacing = false;        // writes gl_FragDepth -> ExecutionMode

  const LoweredArg *find(const llvm::Argument *a) const {
    for (const LoweredArg &la : args)
      if (la.arg == a)
        return &la;
    return nullptr;
  }
};

bool lowerInterface(const InterfaceModel &model, SpirvBuilder &b, TypeMapper &tm,
                    LoweredInterface &out, Diagnostics &diag);

} // namespace airlift
