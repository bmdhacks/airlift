#include "build/GlslEmit.h"

// SPIRV-Cross only. Its bundled `spv::` enum collides with airlift's
// SPIRV-Headers `spv::`, so nothing from the lift engine may be included here.
#include "spirv_glsl.hpp"
#include "spirv_reflect.hpp"

namespace airlift {

GlslResult emitGlslEs310(const std::vector<uint32_t> &spirv) {
  GlslResult r;

  // GLSL ES 3.10 source. Match the proven `spirv-cross --version 310 --es`
  // defaults; we already emit combined sampler2D + palette texelFetch in the
  // SPIR-V, so do NOT enable combined-image-sampler remapping (it would rename
  // them to SPIRV_Cross_Combined*).
  try {
    spirv_cross::CompilerGLSL glsl(spirv.data(), spirv.size());
    spirv_cross::CompilerGLSL::Options opts;
    opts.version = 310;
    opts.es = true;
    glsl.set_common_options(opts);
    r.glsl = glsl.compile();
  } catch (const spirv_cross::CompilerError &e) {
    r.ok = false;
    r.err = e.what();
    return r; // ES-incompatible (the 3 mac-only selectionOutlines*) lands here
  }

  // Reflection sidecar (textures / ubos the gothic runtime binds by name).
  try {
    spirv_cross::CompilerReflection refl(spirv.data(), spirv.size());
    refl.set_format("json");
    r.reflJson = refl.compile();
  } catch (const spirv_cross::CompilerError &e) {
    r.ok = false;
    r.err = std::string("reflect: ") + e.what();
    return r;
  }

  r.ok = true;
  return r;
}

namespace {
std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r");
  if (a == std::string::npos)
    return std::string();
  size_t b = s.find_last_not_of(" \t\r");
  return s.substr(a, b - a + 1);
}
} // namespace

int applyClipTransform(const std::string &key, std::string &glsl) {
  // Strip the worldPos clip-discards from a cutteranim CLIP *fragment* shader,
  // EXCEPT the kraken (cutteranim_CLIP_PALETTE_PALETTE_GLOBAL), which the runtime
  // keeps as a real-clip shader. font_* CLIP shaders are not cutteranim and are
  // never touched. This reproduces the shipped clip-free fallback the geometric
  // scissor depends on (frag_has_clip==false -> empty-tile suppression).
  auto starts = [&](const char *p) { return key.rfind(p, 0) == 0; };
  bool match = starts("cutteranim") &&
               key.find("CLIP") != std::string::npos &&
               key.find(".frag") != std::string::npos &&
               !starts("cutteranim_CLIP_PALETTE_PALETTE_GLOBAL");
  if (!match)
    return 0;

  std::vector<std::string> lines;
  for (size_t p = 0;;) {
    size_t nl = glsl.find('\n', p);
    if (nl == std::string::npos) {
      lines.push_back(glsl.substr(p));
      break;
    }
    lines.push_back(glsl.substr(p, nl - p));
    p = nl + 1;
  }

  // spirv-cross emits each clip test as a fixed 4-line block:
  //     if (!(!(worldPos.x <= g_cbuffer_1_1.g_refractionData.x)))
  //     {
  //         discard;
  //     }
  // Drop the whole block; the alpha discard (`if (!(!(_NN.w <= 0.0)))`) has no
  // `worldPos` token and is preserved.
  std::vector<std::string> kept;
  int removed = 0;
  for (size_t i = 0; i < lines.size();) {
    const std::string &ln = lines[i];
    bool clipIf = ln.find("worldPos") != std::string::npos &&
                  ln.find("if (") != std::string::npos &&
                  (ln.find("<=") != std::string::npos ||
                   ln.find(">=") != std::string::npos);
    if (clipIf && i + 3 < lines.size() && trim(lines[i + 1]) == "{" &&
        trim(lines[i + 2]) == "discard;" && trim(lines[i + 3]) == "}") {
      kept.push_back("    // clip-removed (baked clip-free fallback)");
      ++removed;
      i += 4;
      continue;
    }
    kept.push_back(ln);
    ++i;
  }

  std::string out;
  for (size_t i = 0; i < kept.size(); ++i) {
    out += kept[i];
    if (i + 1 < kept.size())
      out += '\n';
  }
  glsl = out;
  return removed;
}

} // namespace airlift
