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
      // Varying Location: TEXCOORD/user index for now (see PLAN open item).
      int loc = a.userIndex >= 0 ? a.userIndex : a.location;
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
      if (a.set >= 0)
        b.decorate(var, spv::DecorationDescriptorSet,
                   {static_cast<uint32_t>(a.set)});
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
      if (a.set >= 0)
        b.decorate(var, spv::DecorationDescriptorSet,
                   {static_cast<uint32_t>(a.set)});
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
      if (a.set >= 0)
        b.decorate(var, spv::DecorationDescriptorSet,
                   {static_cast<uint32_t>(a.set)});
      if (a.binding >= 0)
        b.decorate(var, spv::DecorationBinding,
                   {static_cast<uint32_t>(a.binding)});
      if (!a.argName.empty())
        b.addName(var, a.argName);
      out.args.push_back({LoweredArg::Sampler, a.argIndex, a.arg, var, sampTy});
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

  // --- outputs (render targets) ---------------------------------------------
  for (const ReturnField &rf : model.outputs) {
    if (rf.role != Role::RenderTarget) {
      diag.warn("unhandled output role (M2); skipped");
      continue;
    }
    uint32_t valTy = tm.mapTypeName(rf.argTypeName);
    if (!valTy)
      return false;
    uint32_t ptrTy = b.typePointer(spv::StorageClassOutput, valTy);
    uint32_t var = b.globalVariable(ptrTy, spv::StorageClassOutput);
    b.decorate(var, spv::DecorationLocation, {rf.index});
    if (!rf.argName.empty())
      b.addName(var, rf.argName);
    out.outputs.push_back({rf.index, var, valTy});
    out.interfaceIds.push_back(var);
  }

  return true;
}

} // namespace airlift
