#include "spirv/InterfaceLowering.h"

#include "air/AirInterface.h"
#include "spirv/SpirvBuilder.h"
#include "spirv/TypeMapper.h"

#include "airlift/Diagnostics.h"

#include "llvm/IR/Argument.h"

using namespace llvm;

namespace airlift {

bool lowerInterface(const InterfaceModel &model, SpirvBuilder &b, TypeMapper &tm,
                    LoweredInterface &out, Diagnostics &diag) {
  // --- inputs / resources (function arguments) ------------------------------
  for (const ArgInterface &a : model.args) {
    switch (a.role) {
    case Role::FragmentInput:
    case Role::VertexInput: {
      if (!a.arg) {
        diag.error("input arg has no matching LLVM argument");
        return false;
      }
      uint32_t valTy = tm.mapValueType(a.arg->getType());
      if (!valTy)
        return false;
      uint32_t ptrTy = b.typePointer(spv::StorageClassInput, valTy);
      uint32_t var = b.globalVariable(ptrTy, spv::StorageClassInput);
      // Varying Location. Vertex inputs carry an explicit attribute location
      // (air.location_index[0], stored in a.binding). Fragment-input varyings
      // have none, so use the argument index (= the I/O struct field index),
      // which matches the producing vertex shader's output Location.
      int loc = a.role == Role::VertexInput ? a.binding
                                            : static_cast<int>(a.argIndex);
      if (loc >= 0)
        b.decorate(var, spv::DecorationLocation, {static_cast<uint32_t>(loc)});
      if (!a.argName.empty())
        b.addName(var, a.argName);
      out.args.push_back({LoweredArg::Input, a.argIndex, a.arg, var, valTy});
      out.interfaceIds.push_back(var);
      break;
    }
    case Role::Buffer: {
      uint32_t structTy = tm.mapUboStruct(a);
      if (!structTy)
        return false;
      uint32_t ptrTy = b.typePointer(spv::StorageClassUniform, structTy);
      uint32_t var = b.globalVariable(ptrTy, spv::StorageClassUniform);
      // DescriptorSet is always 0: the second air.location_index int is a Metal
      // arg-tier count, not a Vulkan set. Binding = air.location_index[0].
      // gothic remaps these to GL slots at runtime via the reflection JSON, so
      // the absolute numbers need not match the Vulkan-build oracle.
      b.decorate(var, spv::DecorationDescriptorSet, {0});
      if (a.binding >= 0)
        b.decorate(var, spv::DecorationBinding,
                   {static_cast<uint32_t>(a.binding)});
      if (!a.argName.empty())
        b.addName(var, a.argName);
      for (unsigned i = 0; i < a.uboMembers.size(); ++i)
        if (!a.uboMembers[i].memberName.empty())
          b.addMemberName(structTy, i, a.uboMembers[i].memberName);
      out.args.push_back({LoweredArg::Buffer, a.argIndex, a.arg, var, structTy});
      break;
    }
    case Role::Texture: {
      uint32_t imgTy = tm.mapImageType(a.argTypeName);
      if (!imgTy)
        return false;
      uint32_t ptrTy = b.typePointer(spv::StorageClassUniformConstant, imgTy);
      uint32_t var = b.globalVariable(ptrTy, spv::StorageClassUniformConstant);
      // DescriptorSet is always 0: the second air.location_index int is a Metal
      // arg-tier count, not a Vulkan set. Binding = air.location_index[0].
      // gothic remaps these to GL slots at runtime via the reflection JSON, so
      // the absolute numbers need not match the Vulkan-build oracle.
      b.decorate(var, spv::DecorationDescriptorSet, {0});
      if (a.binding >= 0)
        b.decorate(var, spv::DecorationBinding,
                   {static_cast<uint32_t>(a.binding)});
      if (!a.argName.empty())
        b.addName(var, a.argName);
      out.args.push_back({LoweredArg::Texture, a.argIndex, a.arg, var, imgTy});
      break;
    }
    case Role::Sampler: {
      uint32_t sampTy = b.typeSampler();
      uint32_t ptrTy = b.typePointer(spv::StorageClassUniformConstant, sampTy);
      uint32_t var = b.globalVariable(ptrTy, spv::StorageClassUniformConstant);
      // DescriptorSet is always 0: the second air.location_index int is a Metal
      // arg-tier count, not a Vulkan set. Binding = air.location_index[0].
      // gothic remaps these to GL slots at runtime via the reflection JSON, so
      // the absolute numbers need not match the Vulkan-build oracle.
      b.decorate(var, spv::DecorationDescriptorSet, {0});
      if (a.binding >= 0)
        b.decorate(var, spv::DecorationBinding,
                   {static_cast<uint32_t>(a.binding)});
      if (!a.argName.empty())
        b.addName(var, a.argName);
      out.args.push_back({LoweredArg::Sampler, a.argIndex, a.arg, var, sampTy});
      break;
    }
    case Role::VertexId: {
      // gl_VertexID: a BuiltIn Input (no Location). The arg is the i32 selector
      // of the fullscreen-triangle switch. SPIRV-Cross lowers BuiltIn
      // VertexIndex -> gl_VertexIndex -> gl_VertexID for GLSL ES.
      if (!a.arg) {
        diag.error("vertex_id arg has no matching LLVM argument");
        return false;
      }
      uint32_t valTy = tm.mapValueType(a.arg->getType());
      if (!valTy)
        return false;
      uint32_t ptrTy = b.typePointer(spv::StorageClassInput, valTy);
      uint32_t var = b.globalVariable(ptrTy, spv::StorageClassInput);
      b.decorate(var, spv::DecorationBuiltIn, {spv::BuiltInVertexIndex});
      if (!a.argName.empty())
        b.addName(var, a.argName);
      out.args.push_back({LoweredArg::Input, a.argIndex, a.arg, var, valTy});
      out.interfaceIds.push_back(var);
      break;
    }
    case Role::Position:
      // Fragment FragCoord: unused in the M2 corpus shader -> omit entirely
      // (a declared-but-unused builtin Input is dead weight / interface noise).
      break;
    default:
      diag.warn("unhandled input role (M2); arg skipped");
      break;
    }
  }

  // --- outputs (render targets / vertex position + varyings) ----------------
  for (const ReturnField &rf : model.outputs) {
    if (rf.role != Role::Position && rf.role != Role::RenderTarget &&
        rf.role != Role::VertexOutput && rf.role != Role::Depth) {
      diag.warn("unhandled output role; skipped");
      continue;
    }
    uint32_t valTy = tm.mapTypeName(rf.argTypeName);
    if (!valTy)
      return false;
    uint32_t ptrTy = b.typePointer(spv::StorageClassOutput, valTy);
    uint32_t var = b.globalVariable(ptrTy, spv::StorageClassOutput);
    if (rf.role == Role::Position)
      // Vertex clip-space position -> gl_Position (BuiltIn, no Location). No
      // Y-flip: gothic's runtime appends it at load.
      b.decorate(var, spv::DecorationBuiltIn, {spv::BuiltInPosition});
    else if (rf.role == Role::Depth) {
      // Fragment depth -> gl_FragDepth (BuiltIn, no Location). Requires the
      // DepthReplacing execution mode (set on the entry point in lift()).
      b.decorate(var, spv::DecorationBuiltIn, {spv::BuiltInFragDepth});
      out.depthReplacing = true;
    } else
      // Render-target index (fragment) or varying field index (vertex output).
      b.decorate(var, spv::DecorationLocation, {rf.index});
    if (!rf.argName.empty())
      b.addName(var, rf.argName);
    out.outputs.push_back({rf.index, var, valTy});
    out.interfaceIds.push_back(var);
  }

  return true;
}

} // namespace airlift
