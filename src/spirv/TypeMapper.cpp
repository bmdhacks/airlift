#include "spirv/TypeMapper.h"

#include "air/AirInterface.h"
#include "spirv/SpirvBuilder.h"

#include "airlift/Diagnostics.h"

#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Type.h"

using namespace llvm;

namespace airlift {

uint32_t TypeMapper::mapValueType(const Type *ty) {
  if (ty->isFloatTy())
    return b_.typeFloat(32);
  if (ty->isIntegerTy(1))
    return b_.typeBool();
  if (ty->isIntegerTy())
    return b_.typeInt(ty->getIntegerBitWidth(), /*signedness=*/0);
  if (auto *vt = dyn_cast<FixedVectorType>(ty)) {
    uint32_t elem = mapValueType(vt->getElementType());
    if (!elem)
      return 0;
    return b_.typeVector(elem, vt->getNumElements());
  }
  diag_.error("unsupported SSA value type in body");
  return 0;
}

uint32_t TypeMapper::mapTypeName(StringRef name) {
  uint32_t f32 = b_.typeFloat(32);
  if (name == "float")
    return f32;
  if (name == "float2")
    return b_.typeVector(f32, 2);
  if (name == "float3")
    return b_.typeVector(f32, 3);
  if (name == "float4")
    return b_.typeVector(f32, 4);
  diag_.error("unsupported UBO member type '" + name.str() + "'");
  return 0;
}

uint32_t TypeMapper::mapImageType(StringRef argTypeName) {
  // M2: only "texture2d<float, ...>". Sampled component is the type before the
  // first comma/'>'; the access qualifier (sample/read) is handled by the
  // sampled flag here (sampled=1 for combined-image-sampler).
  if (!argTypeName.starts_with("texture2d")) {
    diag_.error("unsupported texture type '" + argTypeName.str() + "'");
    return 0;
  }
  // sampled type: parse inside <...>; default float.
  uint32_t sampledType = b_.typeFloat(32);
  return b_.typeImage(sampledType, spv::Dim2D, /*depth=*/0, /*arrayed=*/0,
                      /*ms=*/0, /*sampled=*/1, spv::ImageFormatUnknown);
}

uint32_t TypeMapper::mapUboStruct(const ArgInterface &arg) {
  std::vector<uint32_t> memberTypes;
  memberTypes.reserve(arg.uboMembers.size());
  for (const UboMember &m : arg.uboMembers) {
    uint32_t t = mapTypeName(m.typeName);
    if (!t)
      return 0;
    memberTypes.push_back(t);
  }
  uint32_t structId = b_.typeStruct(memberTypes);
  b_.decorate(structId, spv::DecorationBlock);
  for (unsigned i = 0; i < arg.uboMembers.size(); ++i)
    b_.memberDecorate(structId, i, spv::DecorationOffset,
                      {arg.uboMembers[i].offset});
  return structId;
}

} // namespace airlift
