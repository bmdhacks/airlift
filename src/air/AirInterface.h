#pragma once
// AirInterface — decode !air.fragment / !air.vertex named metadata into a typed
// InterfaceModel. This is the single source of truth for the args->globals
// lowering: each function argument's role, type, binding/location, and (for
// UBOs) std140 member layout, plus the return-struct fields (render targets).
//
// See docs/air-mapping.md Table 2 for the role vocabulary, and copy.frag.ll
// (!9,!11..!18) for the metadata shape this walks.
#include <string>
#include <vector>

#include "airlift/Diagnostics.h"
#include "airlift/Lift.h" // SpirvModule::Stage

namespace llvm {
class Module;
class Function;
class Argument;
} // namespace llvm

namespace airlift {

enum class Role {
  Unknown,
  RenderTarget, // fragment color output
  Position,     // frag: FragCoord (in); vert: Position (out)
  Depth,        // FragDepth output
  VertexId,     // VertexIndex input
  FragmentInput,
  VertexInput,
  VertexOutput,
  Buffer,  // UBO
  Texture, // sampled image
  Sampler,
};

struct UboMember {
  unsigned offset = 0;
  unsigned size = 0;
  std::string typeName;   // e.g. "float4", "float4x4"
  std::string memberName; // e.g. "g_gamma"
};

// One lowered shader argument (an entry-function parameter).
struct ArgInterface {
  unsigned argIndex = 0;
  Role role = Role::Unknown;
  int binding = -1;  // from air.location_index (first int)
  int set = -1;      // from air.location_index (second int)
  int location = -1; // varying Location (resolved by InterfaceLowering policy)
  int userIndex = -1; // from user(TEXCOORDn)
  bool isSample = false;
  bool isRead = false;
  std::string argName;
  std::string argTypeName;
  std::vector<UboMember> uboMembers;
  const llvm::Argument *arg = nullptr;
};

// One return-struct field (a fragment render target).
struct ReturnField {
  unsigned index = 0; // render-target index -> Location
  Role role = Role::RenderTarget;
  std::string argName;
  std::string argTypeName;
};

struct InterfaceModel {
  llvm::Function *entry = nullptr;
  SpirvModule::Stage stage = SpirvModule::Fragment;
  std::vector<ArgInterface> args;
  std::vector<ReturnField> outputs;
};

// Decode the module's stage metadata into `out`. Returns false (with a message
// in `diag`) if no recognized entry metadata is present.
bool decodeInterface(llvm::Module &M, InterfaceModel &out, Diagnostics &diag);

} // namespace airlift
