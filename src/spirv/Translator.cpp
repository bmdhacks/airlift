// Translator — orchestrates the AIR(llvm::Module) -> SPIR-V lift backing Lift.h.
//
// M2 scope: a single straight-line fragment entry (one block, no phi). It wires
// the interface decoder + lowering + type mapper + intrinsic table together and
// walks the entry block instruction-by-instruction, emitting via SpirvBuilder.
// Control-flow structurization (M5/M6) and the OpcodeTranslator split (M4) are
// deliberately not here yet — copy.frag needs neither.
#include "airlift/Lift.h"

#include "air/AirInterface.h"
#include "spirv/InterfaceLowering.h"
#include "spirv/IntrinsicTable.h"
#include "spirv/SpirvBuilder.h"
#include "spirv/TypeMapper.h"

#include "airlift/Diagnostics.h"

#include "spirv/unified1/GLSL.std.450.h"

#include "llvm/ADT/DenseMap.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"

using namespace llvm;

namespace airlift {

namespace {

// A metal::matrix is `{ [C x <R x float>] }` — a struct wrapping one column
// array. SPIR-V models the member directly as OpTypeMatrix (indexed by column),
// so this wrapper struct is transparent when remapping a GEP to an access chain.
bool isMatrixWrapper(const Type *t) {
  const auto *st = dyn_cast<StructType>(t);
  if (!st || st->getNumElements() != 1)
    return false;
  const auto *at = dyn_cast<ArrayType>(st->getElementType(0));
  if (!at)
    return false;
  const auto *vt = dyn_cast<FixedVectorType>(at->getElementType());
  return vt && vt->getElementType()->isFloatTy();
}

// Walks one straight-line function body, emitting SPIR-V into `b`.
class BodyWalker {
public:
  BodyWalker(SpirvBuilder &b, TypeMapper &tm, const LoweredInterface &li,
             uint32_t glslSet, Diagnostics &diag)
      : b_(b), tm_(tm), li_(li), glslSet_(glslSet), diag_(diag) {}

  bool run(Function &entry);

private:
  uint32_t resolveValue(const Value *v);
  uint32_t zeroConst(Type *ty);
  bool translate(Instruction &I);
  bool handleCall(CallInst &call);
  bool handleReturn(ReturnInst &ret);
  uint64_t constIndex(const Value *v);

  SpirvBuilder &b_;
  TypeMapper &tm_;
  const LoweredInterface &li_;
  uint32_t glslSet_;
  Diagnostics &diag_;

  DenseMap<const Value *, uint32_t> valueMap_;
  // Aggregate (struct return) field values, built up by insertvalue.
  DenseMap<const Value *, std::vector<uint32_t>> structFields_;
  bool failed_ = false;
};

uint32_t BodyWalker::zeroConst(Type *ty) {
  if (ty->isFloatTy())
    return b_.constFloat(b_.typeFloat(32), 0.0f);
  if (ty->isIntegerTy())
    return b_.constInt(tm_.mapValueType(ty), 0);
  diag_.error("cannot synthesize zero constant for type");
  failed_ = true;
  return 0;
}

uint32_t BodyWalker::resolveValue(const Value *v) {
  auto it = valueMap_.find(v);
  if (it != valueMap_.end())
    return it->second;

  if (auto *cfp = dyn_cast<ConstantFP>(v)) {
    APFloat apf = cfp->getValueAPF();
    bool lost = false;
    apf.convert(APFloat::IEEEsingle(), APFloat::rmNearestTiesToEven, &lost);
    return b_.constFloat(b_.typeFloat(32), apf.convertToFloat());
  }
  if (auto *ci = dyn_cast<ConstantInt>(v))
    return b_.constInt(tm_.mapValueType(v->getType()),
                       static_cast<uint32_t>(ci->getZExtValue()));

  if (v->getType()->isVectorTy()) {
    if (auto *c = dyn_cast<Constant>(v)) {
      auto *vt = cast<FixedVectorType>(v->getType());
      Type *elemTy = vt->getElementType();
      std::vector<uint32_t> elems;
      elems.reserve(vt->getNumElements());
      for (unsigned i = 0; i < vt->getNumElements(); ++i) {
        Constant *e = c->getAggregateElement(i);
        if (!e || isa<UndefValue>(e))
          elems.push_back(zeroConst(elemTy)); // overwritten lanes; value moot
        else
          elems.push_back(resolveValue(e));
      }
      return b_.constComposite(tm_.mapValueType(vt), elems);
    }
  }

  diag_.error("cannot resolve SSA value to a SPIR-V id");
  failed_ = true;
  return 0;
}

uint64_t BodyWalker::constIndex(const Value *v) {
  if (auto *ci = dyn_cast<ConstantInt>(v))
    return ci->getZExtValue();
  diag_.error("expected a constant index");
  failed_ = true;
  return 0;
}

bool BodyWalker::run(Function &entry) {
  // Preload input varyings once at entry (the args->globals transform).
  for (const LoweredArg &la : li_.args) {
    if (la.kind != LoweredArg::Input)
      continue;
    uint32_t loaded = b_.bodyInst(spv::OpLoad, la.pointeeType, {la.varId});
    valueMap_[la.arg] = loaded;
  }

  for (Instruction &I : entry.getEntryBlock()) {
    if (!translate(I) || failed_)
      return false;
  }
  return true;
}

bool BodyWalker::translate(Instruction &I) {
  switch (I.getOpcode()) {
  case Instruction::ExtractElement: {
    uint32_t ty = tm_.mapValueType(I.getType());
    uint32_t comp = resolveValue(I.getOperand(0));
    uint32_t idx = static_cast<uint32_t>(constIndex(I.getOperand(1)));
    valueMap_[&I] = b_.bodyInst(spv::OpCompositeExtract, ty, {comp, idx});
    return !failed_;
  }
  case Instruction::InsertElement: {
    uint32_t ty = tm_.mapValueType(I.getType());
    uint32_t vec = resolveValue(I.getOperand(0));
    uint32_t elt = resolveValue(I.getOperand(1));
    uint32_t idx = static_cast<uint32_t>(constIndex(I.getOperand(2)));
    valueMap_[&I] = b_.bodyInst(spv::OpCompositeInsert, ty, {elt, vec, idx});
    return !failed_;
  }
  case Instruction::ShuffleVector: {
    auto &sv = cast<ShuffleVectorInst>(I);
    uint32_t ty = tm_.mapValueType(sv.getType());
    uint32_t v1 = resolveValue(sv.getOperand(0));
    // Operand 1 is usually undef (splats reference only operand-0 lanes), but
    // OpVectorShuffle still needs two vector operands — reuse v1.
    Value *op1 = sv.getOperand(1);
    uint32_t v2 = isa<UndefValue>(op1) ? v1 : resolveValue(op1);
    std::vector<uint32_t> ops = {v1, v2};
    for (int m : sv.getShuffleMask())
      ops.push_back(m < 0 ? 0xFFFFFFFFu : static_cast<uint32_t>(m));
    valueMap_[&I] = b_.bodyInst(spv::OpVectorShuffle, ty, ops);
    return !failed_;
  }
  case Instruction::InsertValue: {
    auto &iv = cast<InsertValueInst>(I);
    std::vector<uint32_t> fields;
    const Value *agg = iv.getAggregateOperand();
    auto fit = structFields_.find(agg);
    if (fit != structFields_.end())
      fields = fit->second;
    if (iv.getNumIndices() != 1) {
      diag_.error("nested insertvalue not supported (M2)");
      return false;
    }
    unsigned idx = iv.getIndices()[0];
    uint32_t val = resolveValue(iv.getInsertedValueOperand());
    if (fields.size() <= idx)
      fields.resize(idx + 1, 0);
    fields[idx] = val;
    structFields_[&I] = std::move(fields);
    return !failed_;
  }
  case Instruction::FSub:
  case Instruction::FAdd:
  case Instruction::FMul:
  case Instruction::FDiv: {
    spv::Op op = I.getOpcode() == Instruction::FSub   ? spv::OpFSub
                 : I.getOpcode() == Instruction::FAdd ? spv::OpFAdd
                 : I.getOpcode() == Instruction::FMul ? spv::OpFMul
                                                      : spv::OpFDiv;
    uint32_t ty = tm_.mapValueType(I.getType());
    uint32_t a = resolveValue(I.getOperand(0));
    uint32_t c = resolveValue(I.getOperand(1));
    valueMap_[&I] = b_.bodyInst(op, ty, {a, c});
    return !failed_;
  }
  case Instruction::GetElementPtr: {
    auto &gep = cast<GetElementPtrInst>(I);
    const LoweredArg *base =
        li_.find(dyn_cast<Argument>(gep.getPointerOperand()));
    if (!base || base->kind != LoweredArg::Buffer) {
      diag_.error("getelementptr base is not a known buffer argument");
      return false;
    }
    // Walk the LLVM aggregate types alongside the indices, emitting access-chain
    // indices as 32-bit constants (never i64 — that would need the Int64 cap).
    // The leading i64 0 pointer deref is consumed without an index; a
    // metal::matrix wrapper struct is transparent (its i32 0 is dropped) so a
    // matrix maps to a single SPIR-V column index.
    uint32_t u32 = b_.typeInt(32, 0);
    std::vector<uint32_t> ops = {base->varId};
    Type *cur = gep.getSourceElementType();
    bool first = true;
    for (auto it = gep.idx_begin(); it != gep.idx_end(); ++it) {
      if (first) { // i64 0 pointer deref
        first = false;
        continue;
      }
      Value *idxV = it->get();
      if (auto *st = dyn_cast<StructType>(cur)) {
        if (isMatrixWrapper(st)) {
          cur = st->getElementType(0); // descend into the column array
          continue;                    // drop the transparent i32 0
        }
        uint64_t m = constIndex(idxV);
        ops.push_back(b_.constInt(u32, static_cast<uint32_t>(m)));
        cur = st->getElementType(static_cast<unsigned>(m));
      } else if (auto *at = dyn_cast<ArrayType>(cur)) {
        ops.push_back(b_.constInt(u32, static_cast<uint32_t>(constIndex(idxV))));
        cur = at->getElementType();
      } else if (auto *vt = dyn_cast<FixedVectorType>(cur)) {
        ops.push_back(b_.constInt(u32, static_cast<uint32_t>(constIndex(idxV))));
        cur = vt->getElementType();
      } else {
        diag_.error("unsupported getelementptr index path");
        return false;
      }
      if (failed_)
        return false;
    }
    uint32_t pointee = tm_.mapValueType(cur);
    if (!pointee)
      return false;
    uint32_t ptrTy = b_.typePointer(spv::StorageClassUniform, pointee);
    valueMap_[&I] = b_.bodyInst(spv::OpAccessChain, ptrTy, ops);
    return !failed_;
  }
  case Instruction::Load: {
    auto &ld = cast<LoadInst>(I);
    uint32_t ptr = resolveValue(ld.getPointerOperand());
    uint32_t ty = tm_.mapValueType(ld.getType());
    valueMap_[&I] = b_.bodyInst(spv::OpLoad, ty, {ptr});
    return !failed_;
  }
  case Instruction::Call:
    return handleCall(cast<CallInst>(I));
  case Instruction::Ret:
    return handleReturn(cast<ReturnInst>(I));
  default:
    diag_.error("unsupported LLVM opcode in body: " +
                std::string(I.getOpcodeName()));
    return false;
  }
}

bool BodyWalker::handleCall(CallInst &call) {
  Function *callee = call.getCalledFunction();
  if (!callee) {
    diag_.error("indirect call not supported");
    return false;
  }
  IntrinsicAction act = lookupIntrinsic(callee->getName());
  uint32_t resultTy = tm_.mapValueType(call.getType());

  switch (act.kind) {
  case IntrinsicAction::ImageSample: {
    const LoweredArg *tex = li_.find(dyn_cast<Argument>(call.getArgOperand(0)));
    const LoweredArg *smp = li_.find(dyn_cast<Argument>(call.getArgOperand(1)));
    if (!tex || tex->kind != LoweredArg::Texture || !smp ||
        smp->kind != LoweredArg::Sampler) {
      diag_.error("sample_texture: args are not a texture+sampler pair");
      return false;
    }
    uint32_t imgVal = b_.bodyInst(spv::OpLoad, tex->pointeeType, {tex->varId});
    uint32_t smpVal = b_.bodyInst(spv::OpLoad, smp->pointeeType, {smp->varId});
    uint32_t siTy = b_.typeSampledImage(tex->pointeeType);
    uint32_t si = b_.bodyInst(spv::OpSampledImage, siTy, {imgVal, smpVal});
    uint32_t coord = resolveValue(call.getArgOperand(2));
    // M2: plain implicit-lod sample, no optional image operands.
    valueMap_[&call] =
        b_.bodyInst(spv::OpImageSampleImplicitLod, resultTy, {si, coord});
    return !failed_;
  }
  case IntrinsicAction::ExtInst: {
    std::vector<uint32_t> ops = {glslSet_, act.extOp};
    for (Value *a : call.args())
      ops.push_back(resolveValue(a));
    valueMap_[&call] = b_.bodyInst(spv::OpExtInst, resultTy, ops);
    return !failed_;
  }
  case IntrinsicAction::CoreOp: {
    // A core op that takes the call args verbatim (OpDot, OpFwidth, OpDPdx/y,
    // OpFMod, OpConvert*). Result type from the call's LLVM type.
    std::vector<uint32_t> ops;
    for (Value *a : call.args())
      ops.push_back(resolveValue(a));
    valueMap_[&call] = b_.bodyInst(act.coreOp, resultTy, ops);
    return !failed_;
  }
  case IntrinsicAction::ImageQuery: {
    // air.get_{width,height}_texture_2d(texture, lod) -> OpImageQuerySizeLod
    // (an ivec2 for a 2D image) then extract the requested component.
    const LoweredArg *tex = li_.find(dyn_cast<Argument>(call.getArgOperand(0)));
    if (!tex || tex->kind != LoweredArg::Texture) {
      diag_.error("image query: arg 0 is not a texture");
      return false;
    }
    b_.addCapability(spv::CapabilityImageQuery);
    uint32_t imgVal = b_.bodyInst(spv::OpLoad, tex->pointeeType, {tex->varId});
    uint32_t lod = resolveValue(call.getArgOperand(1));
    uint32_t ivec2 = b_.typeVector(b_.typeInt(32, 0), 2);
    uint32_t size =
        b_.bodyInst(spv::OpImageQuerySizeLod, ivec2, {imgVal, lod});
    valueMap_[&call] =
        b_.bodyInst(spv::OpCompositeExtract, resultTy, {size, act.component});
    return !failed_;
  }
  default:
    diag_.error(("unsupported intrinsic: " + callee->getName()).str());
    return false;
  }
}

bool BodyWalker::handleReturn(ReturnInst &ret) {
  Value *rv = ret.getReturnValue();
  if (rv) {
    auto fit = structFields_.find(rv);
    if (fit != structFields_.end()) {
      // Struct return: store each field into its render-target output.
      for (const LoweredOutput &out : li_.outputs) {
        if (out.rtIndex < fit->second.size())
          b_.bodyInstNoResult(spv::OpStore,
                              {out.varId, fit->second[out.rtIndex]});
      }
    } else if (!li_.outputs.empty()) {
      // Single non-struct value -> the first output.
      b_.bodyInstNoResult(spv::OpStore,
                          {li_.outputs[0].varId, resolveValue(rv)});
    }
  }
  b_.bodyInstNoResult(spv::OpReturn, {});
  return !failed_;
}

} // namespace

bool lift(Module &air, const LiftOptions & /*opts*/, SpirvModule &out,
          Diagnostics &diag) {
  InterfaceModel model;
  if (!decodeInterface(air, model, diag))
    return false;

  SpirvBuilder b;
  TypeMapper tm(b, diag);

  b.addCapability(spv::CapabilityShader);
  uint32_t glslSet = b.importExtInstSet("GLSL.std.450");
  b.setMemoryModel(spv::AddressingModelLogical, spv::MemoryModelGLSL450);

  LoweredInterface li;
  if (!lowerInterface(model, b, tm, li, diag))
    return false;

  // Entry function: void main().
  uint32_t voidTy = b.typeVoid();
  uint32_t fnTy = b.typeFunction(voidTy);
  uint32_t fnId = b.allocId();
  spv::ExecutionModel em = model.stage == SpirvModule::Vertex
                               ? spv::ExecutionModelVertex
                               : spv::ExecutionModelFragment;
  b.addEntryPoint(em, fnId, "main", li.interfaceIds);
  if (model.stage == SpirvModule::Fragment)
    b.addExecutionMode(fnId, spv::ExecutionModeOriginUpperLeft);
  b.addName(fnId, "main");

  b.emitFunctionHeader(fnId, voidTy, fnTy);
  b.emitLabel();

  BodyWalker walker(b, tm, li, glslSet, diag);
  if (!walker.run(*model.entry))
    return false;

  b.emitFunctionEnd();

  out.words = b.serialize();
  out.entryName = "main";
  out.stage = model.stage;
  return !diag.hasError();
}

} // namespace airlift
