#pragma once
// TypeMapper — map AIR/LLVM types to SPIR-V type ids via the SpirvBuilder.
//
// Three sources of type information:
//   * llvm::Type*       — SSA value types in the body (float, vecN, iN, bool);
//   * air.arg_type_name — resource type strings ("texture2d<float, sample>");
//   * air.struct_type_info — std140 UBO member layout (offsets reused verbatim).
#include <cstdint>

#include "llvm/ADT/StringRef.h"

namespace llvm {
class Type;
}

namespace airlift {

class SpirvBuilder;
struct ArgInterface;
class Diagnostics;

class TypeMapper {
public:
  TypeMapper(SpirvBuilder &b, Diagnostics &diag) : b_(b), diag_(diag) {}

  // SSA value type (no pointers): float -> OpTypeFloat, <N x T> -> OpTypeVector,
  // iN -> OpTypeInt, i1 -> OpTypeBool. Returns 0 (with a diag) if unsupported.
  uint32_t mapValueType(const llvm::Type *ty);

  // A type name from air metadata ("float", "float2".."float4"). 0 if unknown.
  uint32_t mapTypeName(llvm::StringRef name);

  // "texture2d<float, sample>" -> OpTypeImage (sampled). 0 if unsupported.
  uint32_t mapImageType(llvm::StringRef argTypeName);

  // Build the std140 UBO struct for a buffer arg: OpTypeStruct of member types,
  // decorated Block + per-member Offset (from air.struct_type_info). Returns the
  // struct type id.
  uint32_t mapUboStruct(const ArgInterface &arg);

private:
  SpirvBuilder &b_;
  Diagnostics &diag_;
};

} // namespace airlift
