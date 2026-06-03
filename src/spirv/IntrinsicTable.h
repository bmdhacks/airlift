#pragma once
// IntrinsicTable — dispatch air.* intrinsic calls to SPIR-V (docs Table 1).
//
// Match is by callee-name prefix after stripping the trailing type suffix
// (".f32" / ".v4f32" / ...). Texture ops map to core image instructions; math
// maps either to a core SPIR-V op (CoreOp) or to a GLSL.std.450 ext-inst
// (ExtInst). M4 widens this from M2's two intrinsics to the straight-line
// breadth of the corpus.
#include <cstdint>

#include "llvm/ADT/StringRef.h"

#include "spirv/unified1/spirv.hpp"

namespace airlift {

struct IntrinsicAction {
  enum Kind {
    None,
    ExtInst,     // OpExtInst into GLSL.std.450 (extOp = GLSLstd450 enum)
    CoreOp,      // a core op taking the call args verbatim (coreOp = spv::Op):
                 // OpDot, OpFwidth, OpDPdx/y, OpFMod, OpConvert*
    ImageSample, // combined-image-sampler -> OpImageSampleImplicitLod
    ImageQuery,  // OpImageQuerySize{,Lod} -> component (0=width, 1=height)
    ImageFetch,  // air.read_texture_2d{,_ms} -> OpImageFetch
    NumSamples,  // air.get_num_samples_texture_2d_ms -> OpImageQuerySamples
    Discard,     // air.discard_fragment -> OpKill (terminates the block)
  } kind = None;
  uint32_t extOp = 0;          // ExtInst: GLSLstd450 enum value
  spv::Op coreOp = spv::OpNop; // CoreOp: the core opcode
  uint32_t component = 0;      // ImageQuery: extracted component index
  bool multisample = false;    // ImageQuery/ImageFetch: MS texture (no Lod)
};

// Returns {None} if `calleeName` is not a recognized air.* intrinsic.
IntrinsicAction lookupIntrinsic(llvm::StringRef calleeName);

} // namespace airlift
