#pragma once
// InterfaceLowering — the structural transform: AIR passes shader I/O as
// function arguments; SPIR-V uses global interface variables + decorations.
// This turns an InterfaceModel into global OpVariables (with Location /
// set+binding / Block decorations) and hands the body walk a map from each
// llvm::Argument to its global, plus the OpEntryPoint interface id list.
#include <cstdint>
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
  enum Kind { Input, Buffer, Texture, Sampler } kind = Input;
  unsigned argIndex = 0;
  const llvm::Argument *arg = nullptr;
  uint32_t varId = 0;
  // Input: SSA value type; Buffer: struct type; Texture: image type;
  // Sampler: sampler type.
  uint32_t pointeeType = 0;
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
