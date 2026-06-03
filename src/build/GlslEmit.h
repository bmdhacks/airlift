#pragma once
// GlslEmit — finish a lifted SPIR-V module to runtime-ready GLSL ES 3.10 for the
// gothic (Mina the Hollower) Metal->GLES port. This is the ONLY translation unit
// that includes SPIRV-Cross headers: its `spv::` enum (from SPIRV-Cross's own
// spirv.hpp) collides with airlift's SPIRV-Headers `spv::`, so it is kept fully
// isolated from the lift engine and exposes only POD across the boundary.
//
// Pipeline owner: `airlift build` (see src/main.cpp). One SPIR-V module ->
//   { GLSL ES 3.10 source, spirv-cross --reflect JSON } + an optional baked
//   clip transform applied to the text.
#include <string>
#include <vector>
#include <cstdint>

namespace airlift {

struct GlslResult {
  std::string glsl;     // #version 310 es source (empty on failure)
  std::string reflJson; // spirv-cross --reflect JSON sidecar (empty on failure)
  bool ok = false;
  std::string err; // spirv_cross::CompilerError text when !ok
};

// Run SPIRV-Cross: CompilerGLSL(version=310, es) for the source and
// CompilerReflection(json) for the sidecar. ES-incompatible shaders (the 3
// mac-only selectionOutlines*) surface here as ok=false with the error text.
// No Y-flip is applied (the gothic runtime appends it at load time).
GlslResult emitGlslEs310(const std::vector<uint32_t> &spirv);

// Bake the shipped clip-free fallback: strip the four worldPos clip-discard
// blocks from a cutteranim CLIP fragment shader, leaving alpha discards intact.
// The gothic runtime's geometric scissor (gl_drawcall.cpp) clips these draws and
// depends on frag_has_clip==false to suppress empty tiles (the frozen-region
// fix). Returns the number of discard blocks removed (0 if the key is not a
// stripped cutteranim CLIP fragment shader). The kraken
// (cutteranim_CLIP_PALETTE_PALETTE_GLOBAL) and all font_* CLIP shaders are
// deliberately left untouched — see the predicate in the .cpp.
int applyClipTransform(const std::string &key, std::string &glsl);

} // namespace airlift
