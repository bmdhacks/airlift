#include "spirv/IntrinsicTable.h"

#include "spirv/unified1/GLSL.std.450.h"

namespace airlift {

namespace {

IntrinsicAction ext(uint32_t op) {
  IntrinsicAction a;
  a.kind = IntrinsicAction::ExtInst;
  a.extOp = op;
  return a;
}

IntrinsicAction core(spv::Op op) {
  IntrinsicAction a;
  a.kind = IntrinsicAction::CoreOp;
  a.coreOp = op;
  return a;
}

IntrinsicAction query(uint32_t component) {
  IntrinsicAction a;
  a.kind = IntrinsicAction::ImageQuery;
  a.component = component;
  return a;
}

// air.convert.<to>.<toty>.<from>.<fromty> -> the matching OpConvert*. The `to`
// and `from` categories are single letters: f=float, u=unsigned, s=signed.
IntrinsicAction convert(llvm::StringRef name) {
  // name == "air.convert.<to>.<toty>.<from>.<fromty>"
  llvm::StringRef rest = name.drop_front(sizeof("air.convert.") - 1);
  char to = rest.empty() ? 0 : rest[0];
  size_t dot = rest.find('.'); // after <to>
  char from = 0;
  if (dot != llvm::StringRef::npos) {
    llvm::StringRef afterToTy = rest.drop_front(dot + 1); // <toty>.<from>...
    size_t dot2 = afterToTy.find('.');
    if (dot2 != llvm::StringRef::npos && dot2 + 1 < afterToTy.size())
      from = afterToTy[dot2 + 1];
  }
  if (to == 'f' && from == 'u')
    return core(spv::OpConvertUToF);
  if (to == 'f' && from == 's')
    return core(spv::OpConvertSToF);
  if (to == 'u' && from == 'f')
    return core(spv::OpConvertFToU);
  if (to == 's' && from == 'f')
    return core(spv::OpConvertFToS);
  return {};
}

} // namespace

IntrinsicAction lookupIntrinsic(llvm::StringRef name) {
  // --- control flow ---------------------------------------------------------
  if (name.starts_with("air.discard_fragment")) {
    IntrinsicAction a;
    a.kind = IntrinsicAction::Discard;
    return a;
  }

  // --- textures -------------------------------------------------------------
  if (name.starts_with("air.sample_texture_2d") ||
      name.starts_with("air.sample_texture_cube"))
    return {IntrinsicAction::ImageSample, 0, spv::OpNop, 0};
  // MS variants must be tested before the plain ones (prefix overlap).
  if (name.starts_with("air.read_texture_2d_ms")) {
    IntrinsicAction a;
    a.kind = IntrinsicAction::ImageFetch;
    a.multisample = true;
    return a;
  }
  if (name.starts_with("air.read_texture_2d")) {
    IntrinsicAction a;
    a.kind = IntrinsicAction::ImageFetch;
    return a;
  }
  if (name.starts_with("air.get_num_samples_texture_2d_ms")) {
    IntrinsicAction a;
    a.kind = IntrinsicAction::NumSamples;
    return a;
  }
  if (name.starts_with("air.get_width_texture_2d_ms")) {
    IntrinsicAction a = query(0);
    a.multisample = true;
    return a;
  }
  if (name.starts_with("air.get_height_texture_2d_ms")) {
    IntrinsicAction a = query(1);
    a.multisample = true;
    return a;
  }
  if (name.starts_with("air.get_width_texture_2d"))
    return query(0);
  if (name.starts_with("air.get_height_texture_2d"))
    return query(1);

  // --- math: GLSL.std.450 ext-insts ----------------------------------------
  if (name.starts_with("air.fast_pow"))
    return ext(GLSLstd450Pow);
  if (name.starts_with("air.mix"))
    return ext(GLSLstd450FMix);
  if (name.starts_with("air.fast_clamp"))
    return ext(GLSLstd450FClamp);
  if (name.starts_with("air.fast_floor"))
    return ext(GLSLstd450Floor);
  // Siblings on the same ext-inst path (no single-block shader; golden-deferred
  // to M5-M7, spirv-val-clean now).
  if (name.starts_with("air.fast_fmax"))
    return ext(GLSLstd450FMax);
  if (name.starts_with("air.fast_sin"))
    return ext(GLSLstd450Sin);
  if (name.starts_with("air.fast_rsqrt"))
    return ext(GLSLstd450InverseSqrt);
  if (name.starts_with("air.fast_fabs"))
    return ext(GLSLstd450FAbs);
  if (name.starts_with("air.sign"))
    return ext(GLSLstd450FSign);

  // --- math: core ops (args verbatim) --------------------------------------
  if (name.starts_with("air.dot"))
    return core(spv::OpDot);
  if (name.starts_with("air.fwidth"))
    return core(spv::OpFwidth);
  // Siblings on the same core-op path (golden-deferred to M5-M7).
  if (name.starts_with("air.fast_fmod"))
    return core(spv::OpFMod);
  if (name.starts_with("air.dfdx"))
    return core(spv::OpDPdx);
  if (name.starts_with("air.dfdy"))
    return core(spv::OpDPdy);

  // --- conversions (core OpConvert*) ---------------------------------------
  if (name.starts_with("air.convert."))
    return convert(name);

  return {};
}

} // namespace airlift
