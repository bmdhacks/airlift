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
  // Matrices: "floatCxR" => C columns, each a vector of R floats. SPIR-V
  // OpTypeMatrix takes (columnType, columnCount).
  if (name.starts_with("float")) {
    StringRef dims = name.drop_front(5); // after "float"
    size_t x = dims.find('x');
    unsigned cols = 0, rows = 0;
    if (x != StringRef::npos && !dims.take_front(x).getAsInteger(10, cols) &&
        !dims.drop_front(x + 1).getAsInteger(10, rows) && cols && rows)
      return b_.typeMatrix(b_.typeVector(f32, rows), cols);
  }
  diag_.error("unsupported UBO member type '" + name.str() + "'");
  return 0;
}

uint32_t TypeMapper::mapImageType(StringRef argTypeName) {
  // "texture2d<float, ...>" / "texturecube<float, ...>". The sampled component
  // is the type before the first comma/'>' (always float in this corpus); the
  // access qualifier (sample/read) is handled by the sampled flag here
  // (sampled=1 for combined-image-sampler). Sampled Cube is core `Shader`.
  spv::Dim dim;
  if (argTypeName.starts_with("texture2d"))
    dim = spv::Dim2D;
  else if (argTypeName.starts_with("texturecube"))
    dim = spv::DimCube;
  else {
    diag_.error("unsupported texture type '" + argTypeName.str() + "'");
    return 0;
  }
  // texture2d_ms<...> is a multisampled image (MS=1); read via OpImageFetch
  // with a Sample operand. Still Sampled=1 (fetched, not storage-accessed).
  uint32_t ms = argTypeName.starts_with("texture2d_ms") ? 1 : 0;
  uint32_t sampledType = b_.typeFloat(32);
  return b_.typeImage(sampledType, dim, /*depth=*/0, /*arrayed=*/0, ms,
                      /*sampled=*/1, spv::ImageFormatUnknown);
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
  for (unsigned i = 0; i < arg.uboMembers.size(); ++i) {
    b_.memberDecorate(structId, i, spv::DecorationOffset,
                      {arg.uboMembers[i].offset});
    // Matrix members (e.g. "float4x4") need explicit majorness + column stride
    // to be a valid explicitly-laid-out Block member. std140 column stride is
    // 16 bytes for any matrix with <= 4 rows (the only kind in this corpus).
    if (arg.uboMembers[i].typeName.find('x') != std::string::npos) {
      b_.memberDecorate(structId, i, spv::DecorationColMajor);
      b_.memberDecorate(structId, i, spv::DecorationMatrixStride, {16});
    }
  }
  return structId;
}

} // namespace airlift
