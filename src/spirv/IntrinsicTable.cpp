#include "spirv/IntrinsicTable.h"

#include "spirv/unified1/GLSL.std.450.h"

namespace airlift {

IntrinsicAction lookupIntrinsic(llvm::StringRef name) {
  // Prefix match (the ".fNN"/".vNxfNN" suffix carries no extra dispatch info
  // for these two; the LLVM operand types drive the result type instead).
  if (name.starts_with("air.sample_texture_2d") ||
      name.starts_with("air.sample_texture_cube"))
    return {IntrinsicAction::ImageSample, 0};
  if (name.starts_with("air.fast_pow"))
    return {IntrinsicAction::ExtInst, GLSLstd450Pow};
  return {};
}

} // namespace airlift
