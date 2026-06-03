#include "spirv/Translator.h"

namespace airlift {

bool translateToSpirv(llvm::Module & /*air*/, std::vector<uint32_t> & /*spirvOut*/,
                      std::string &error) {
  // TODO: implement. Start minimal end-to-end on copy.frag (texture sample + pow),
  // validate with spirv-val, run spirv-cross --version 310 --es, and diff against
  // ~/darling/ports/gothic/shaders_gles/copy.frag.glsl. See docs/air-mapping.md.
  error = "lift/translate not implemented yet — see docs/air-mapping.md";
  return false;
}

} // namespace airlift
