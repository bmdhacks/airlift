#pragma once
// IntrinsicTable — dispatch air.* intrinsic calls to SPIR-V (docs Table 1).
//
// Match is by callee-name prefix after stripping the trailing type suffix
// (".f32" / ".v4f32" / ...). M2 covers only the two intrinsics copy.frag uses;
// M4 widens this table. Texture ops map to core image instructions; math maps
// to GLSL.std.450 ext-insts.
#include <cstdint>

#include "llvm/ADT/StringRef.h"

namespace airlift {

struct IntrinsicAction {
  enum Kind {
    None,
    ExtInst,     // OpExtInst into GLSL.std.450 (extOp = GLSLstd450 enum)
    ImageSample, // combined-image-sampler -> OpImageSampleImplicitLod
  } kind = None;
  uint32_t extOp = 0;
};

// Returns {None} if `calleeName` is not a recognized air.* intrinsic.
IntrinsicAction lookupIntrinsic(llvm::StringRef calleeName);

} // namespace airlift
