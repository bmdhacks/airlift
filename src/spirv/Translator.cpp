// Translator — orchestrates the AIR(llvm::Module) -> SPIR-V lift backing Lift.h.
//
// Stage A (M5): a structurizing walker over the whole function CFG, not just one
// block. It reconstructs SPIR-V *structured* control flow from LLVM's CFG for the
// selection (if/else) case plus `discard`:
//   * two-pass id pre-allocation (every block label + value-producing instruction
//     gets an id up front), so forward branches / loop phis are never a
//     back-reference problem;
//   * PostDominatorTree-driven merge blocks for conditional branches
//     (OpSelectionMerge + OpBranchConditional);
//   * OpPhi at block tops, with killed predecessors (discard -> OpKill) dropped;
//   * reverse-post-order emission.
// Loops (OpLoopMerge) + the shared-merge normalization land in Stage B (M6).
#include "airlift/Lift.h"

#include "air/AirInterface.h"
#include "spirv/InterfaceLowering.h"
#include "spirv/IntrinsicTable.h"
#include "spirv/SpirvBuilder.h"
#include "spirv/TypeMapper.h"

#include "airlift/Diagnostics.h"

#include "spirv/unified1/GLSL.std.450.h"

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/PostOrderIterator.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/Analysis/PostDominators.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/CFG.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Dominators.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/InstrTypes.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"

#include <map>
#include <utility>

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

bool isDiscardCall(const Instruction &I) {
  const auto *ci = dyn_cast<CallInst>(&I);
  if (!ci)
    return false;
  const Function *cf = ci->getCalledFunction();
  return cf && cf->getName().starts_with("air.discard_fragment");
}

// Walks a whole function body, reconstructing structured control flow.
class BodyWalker {
public:
  BodyWalker(SpirvBuilder &b, TypeMapper &tm, const LoweredInterface &li,
             uint32_t glslSet, Diagnostics &diag)
      : b_(b), tm_(tm), li_(li), glslSet_(glslSet), diag_(diag) {}

  bool run(Function &fn);

private:
  // A synthetic block inserted to resolve a shared-merge conflict: it carries
  // the moved OpPhi pairs from one nested construct, then branches to the real
  // merge. See analyze().
  struct SynthPhi {
    uint32_t resultId = 0;
    uint32_t type = 0;
    std::vector<std::pair<const Value *, uint32_t>> incoming; // (value, predLabel)
  };
  struct SynthBlock {
    uint32_t label = 0;
    uint32_t branchTo = 0; // real merge label (or, for a loop header, the body)
    std::vector<SynthPhi> phis;
    // Loop header: emit OpLoopMerge(loopMerge, loopContinue) before the branch.
    bool isLoopHeader = false;
    uint32_t loopMerge = 0;
    uint32_t loopContinue = 0;
  };

  bool analyze(Function &fn);
  void processLoops(Function &fn, const DominatorTree &dt);
  void resolveSharedMerge(BasicBlock &header, BasicBlock &merge,
                          const DominatorTree &dt);
  bool emitBlock(BasicBlock &bb, bool isEntry);
  void emitSynth(const SynthBlock &s);
  void emitPhis(BasicBlock &bb);
  bool emitTerminator(BasicBlock &bb);
  uint32_t succLabel(const BasicBlock *from, const BasicBlock *to);

  uint32_t resolveValue(const Value *v);
  uint32_t zeroConst(Type *ty);
  bool translate(Instruction &I);
  bool handleCall(CallInst &call);
  bool handleReturn(ReturnInst &ret);
  uint64_t constIndex(const Value *v);
  // Load the bare OpTypeImage for a texture arg, OpImage-extracting it when the
  // texture was fused into a combined sampler2D (Combined kind).
  uint32_t loadImage(const LoweredArg &tex);
  // Palette harden: rewrite a g_pal/g_globalPal sample as integer texelFetch.
  // Returns true (and emits into valueMap_[&call]) on the expected SSA idiom;
  // false (after a loud diagnostic) if the idiom didn't match -> caller falls
  // back to a normal sample.
  bool emitPaletteFetch(CallInst &call, const LoweredArg &combined,
                        uint32_t sampledImageVal, uint32_t resultTy);
  void paletteShapeMiss(const LoweredArg &combined);

  SpirvBuilder &b_;
  TypeMapper &tm_;
  const LoweredInterface &li_;
  uint32_t glslSet_;
  Diagnostics &diag_;

  // Pre-allocated ids: every value-producing instruction (valueMap_) and every
  // block label (labelId_). valueMap_ also holds arg input loads (set at entry).
  DenseMap<const Value *, uint32_t> valueMap_;
  DenseMap<const BasicBlock *, uint32_t> labelId_;
  // Blocks that contain air.discard_fragment: lowered to OpKill (a terminator),
  // so they have no outgoing edge and are dropped from any merge's OpPhi.
  DenseSet<const BasicBlock *> killed_;
  // Conditional-branch block -> its SPIR-V merge LABEL (real or synthetic).
  DenseMap<const BasicBlock *, uint32_t> mergeLabel_;
  // Shared-merge resolution: an edge (from,to) that must be rerouted to a
  // synthetic block's label instead of `to`'s real label.
  std::map<std::pair<const BasicBlock *, const BasicBlock *>, uint32_t> redirect_;
  // For a real merge block: incoming pred blocks whose OpPhi pairs were moved to
  // a synthetic block (skip them in the merge's own OpPhi).
  DenseMap<const BasicBlock *, DenseSet<const BasicBlock *>> phiDropPred_;
  // Extra OpPhi pairs to append to a phi (the synthetic block's result + label).
  DenseMap<const PHINode *, std::vector<std::pair<uint32_t, uint32_t>>> phiExtra_;
  // Synthetic blocks, and which real block to emit them before.
  std::vector<SynthBlock> synthBlocks_;
  DenseMap<const BasicBlock *, std::vector<unsigned>> synthBefore_;
  // Merge blocks already claimed by a construct (first claimant = outermost).
  DenseMap<const BasicBlock *, const BasicBlock *> mergeOwner_;
  // Loop latches (the back-edge block): their conditional branch is the loop
  // exit test (OpBranchConditional governed by the header's OpLoopMerge), NOT a
  // selection -> no OpSelectionMerge, and skipped in selection-merge claiming.
  DenseSet<const BasicBlock *> loopLatch_;
  // Loop headers whose OpPhis were relocated onto a synthetic loop-header block;
  // skip emitting their phis at the real header.
  DenseSet<const BasicBlock *> loopHeaderMoved_;
  // Per (phiBlock, incomingBlock): remap the OpPhi's parent label (a loop's exit
  // edge flows through a synthetic loop-merge block).
  std::map<std::pair<const BasicBlock *, const BasicBlock *>, uint32_t>
      phiPredRemap_;
  // Aggregate (struct return) field values, built up by insertvalue.
  DenseMap<const Value *, std::vector<uint32_t>> structFields_;
  bool blockKilled_ = false;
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
  if (auto *ci = dyn_cast<ConstantInt>(v)) {
    if (ci->getType()->isIntegerTy(1)) // bool: OpConstantTrue/False, not OpConstant
      return b_.constBool(!ci->isZero());
    return b_.constInt(tm_.mapValueType(v->getType()),
                       static_cast<uint32_t>(ci->getZExtValue()));
  }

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

bool BodyWalker::analyze(Function &fn) {
  // Two-pass id pre-allocation + discard scan.
  for (BasicBlock &bb : fn) {
    labelId_[&bb] = b_.allocId();
    for (Instruction &I : bb)
      if (!I.getType()->isVoidTy())
        valueMap_[&I] = b_.allocId();
    if (llvm::any_of(bb, [](const Instruction &I) { return isDiscardCall(I); }))
      killed_.insert(&bb);
  }

  PostDominatorTree pdt;
  pdt.recalculate(fn);
  DominatorTree dt(fn);

  // Loops first: they install synthetic header/merge blocks and mark latches,
  // which the selection pass below must skip.
  processLoops(fn, dt);
  if (failed_)
    return false;

  // Selection merges = the immediate post-dominator of each conditional branch.
  // Walk headers in reverse-post-order so the OUTERMOST claims a shared merge
  // first; any nested header that wants the same merge gets a synthetic one.
  ReversePostOrderTraversal<Function *> rpo(&fn);
  for (BasicBlock *bb : rpo) {
    // A selection construct = a block with >1 successor (conditional branch or
    // switch). Its merge is its immediate post-dominator. (Loops, when added,
    // are claimed separately via OpLoopMerge.)
    if (loopLatch_.count(bb)) // the loop exit test, not a selection
      continue;
    Instruction *term = bb->getTerminator();
    bool isSelection =
        (isa<BranchInst>(term) && cast<BranchInst>(term)->isConditional()) ||
        isa<SwitchInst>(term);
    if (!isSelection)
      continue;
    auto *node = pdt.getNode(bb);
    BasicBlock *merge =
        node && node->getIDom() ? node->getIDom()->getBlock() : nullptr;
    if (!merge) {
      diag_.error("no post-dominator merge for conditional branch");
      return false;
    }
    if (mergeOwner_.insert({merge, bb}).second) {
      mergeLabel_[bb] = labelId_[merge]; // first (outermost) claimant
    } else {
      resolveSharedMerge(*bb, *merge, dt); // nested -> synthetic merge block
      if (failed_)
        return false;
    }
  }
  return true;
}

// SPIR-V forbids one block being the merge of two constructs. When a nested
// header `header` post-dominates to an already-claimed `merge`, splice in a
// synthetic merge block S: reroute the inner region's edges into `merge` to S,
// move the corresponding OpPhi pairs onto S, and have S branch to `merge`.
void BodyWalker::resolveSharedMerge(BasicBlock &header, BasicBlock &merge,
                                    const DominatorTree &dt) {
  SynthBlock s;
  s.label = b_.allocId();
  s.branchTo = labelId_[&merge];

  bool anyLive = false;
  for (BasicBlock *p : predecessors(&merge)) {
    if (!dt.dominates(&header, p)) // outside the inner region: stays on `merge`
      continue;
    redirect_[{p, &merge}] = s.label;
    phiDropPred_[&merge].insert(p);
    if (!killed_.count(p))
      anyLive = true;
  }
  if (!anyLive) {
    diag_.error("degenerate shared-merge (all inner edges discard)");
    failed_ = true;
    return;
  }

  // Split each of merge's phis: inner-pred pairs move to a phi on S; S then
  // contributes one (result, S) pair back to merge's phi.
  for (PHINode &phi : merge.phis()) {
    SynthPhi sp;
    sp.type = tm_.mapValueType(phi.getType());
    for (unsigned i = 0; i < phi.getNumIncomingValues(); ++i) {
      BasicBlock *ib = phi.getIncomingBlock(i);
      if (!dt.dominates(&header, ib) || killed_.count(ib))
        continue;
      sp.incoming.push_back({phi.getIncomingValue(i), labelId_[ib]});
    }
    if (sp.incoming.empty())
      continue;
    sp.resultId = b_.allocId();
    phiExtra_[&phi].push_back({sp.resultId, s.label});
    s.phis.push_back(std::move(sp));
  }

  mergeLabel_[&header] = s.label;
  synthBefore_[&merge].push_back(synthBlocks_.size());
  synthBlocks_.push_back(std::move(s));
}

// SPIR-V loops need a header block carrying OpLoopMerge whose only terminator is
// a branch into the body. Our corpus loop is a do-while whose LLVM header also
// begins a selection (so it can't host OpLoopMerge), and whose single exit block
// is shared with an enclosing selection's merge. We resolve both by splicing in
// two synthetic blocks per loop:
//   SH (synthetic header): the relocated loop OpPhis + OpLoopMerge SL, latch ->
//                          OpBranch realHeader. Entry & back-edges retarget here.
//   SL (synthetic merge):  OpBranch realExit. The latch's exit edge retargets
//                          here, so the loop nests inside the enclosing selection
//                          (whose merge stays the real exit block).
void BodyWalker::processLoops(Function &fn, const DominatorTree &dt) {
  LoopInfo loops(dt);
  // RPO so a containing loop is processed before any nested one (none nest in
  // the corpus, but keep the order well-defined).
  for (Loop *L : loops) {
    BasicBlock *header = L->getHeader();
    BasicBlock *latch = L->getLoopLatch();
    BasicBlock *preheader = L->getLoopPreheader();
    SmallVector<BasicBlock *, 4> exits;
    L->getExitBlocks(exits);
    // Only the simple single-latch / single-exit / preheadered do-while shape is
    // supported (the entire corpus). Anything else: stop with a diagnostic.
    bool uniformExit = !exits.empty();
    for (BasicBlock *e : exits)
      if (e != exits[0])
        uniformExit = false;
    if (!latch || !preheader || !uniformExit) {
      diag_.error("unsupported loop shape (need single latch/exit/preheader)");
      failed_ = true;
      return;
    }
    BasicBlock *exit = exits[0];

    SynthBlock sh;
    sh.label = b_.allocId();
    SynthBlock sl;
    sl.label = b_.allocId();

    sh.isLoopHeader = true;
    sh.loopMerge = sl.label;
    sh.loopContinue = labelId_[latch];
    sh.branchTo = labelId_[header];
    // Relocate the header's OpPhis onto SH (same result ids; predecessors
    // preheader/latch now branch to SH, so their labels are unchanged).
    for (PHINode &phi : header->phis()) {
      SynthPhi sp;
      sp.type = tm_.mapValueType(phi.getType());
      sp.resultId = valueMap_[&phi];
      for (unsigned i = 0; i < phi.getNumIncomingValues(); ++i)
        sp.incoming.push_back(
            {phi.getIncomingValue(i), labelId_[phi.getIncomingBlock(i)]});
      sh.phis.push_back(std::move(sp));
    }
    loopHeaderMoved_.insert(header);

    sl.branchTo = labelId_[exit];

    // Retarget edges: preheader/latch -> header become -> SH; latch -> exit
    // becomes -> SL.
    redirect_[{preheader, header}] = sh.label;
    redirect_[{latch, header}] = sh.label;
    redirect_[{latch, exit}] = sl.label;
    loopLatch_.insert(latch);
    // The continue target (latch) cannot also be a selection's merge block. Pre-
    // claim it so any in-loop selection that post-dominates to the latch is
    // routed through resolveSharedMerge -> a synthetic merge inside the loop body
    // that branches to the latch. (sentinel owner = latch itself.)
    mergeOwner_[latch] = latch;
    // The exit's OpPhi sees the loop value arriving from SL, not the latch.
    phiPredRemap_[{exit, latch}] = sl.label;

    synthBefore_[header].push_back(synthBlocks_.size());
    synthBlocks_.push_back(std::move(sh));
    synthBefore_[exit].push_back(synthBlocks_.size());
    synthBlocks_.push_back(std::move(sl));
  }
}

bool BodyWalker::run(Function &fn) {
  if (!analyze(fn))
    return false;

  ReversePostOrderTraversal<Function *> rpo(&fn);
  bool first = true;
  for (BasicBlock *bb : rpo) {
    // Synthetic merge blocks are emitted just before their real merge block
    // (after the inner region, which precedes the merge in RPO).
    auto sit = synthBefore_.find(bb);
    if (sit != synthBefore_.end())
      for (unsigned idx : sit->second)
        emitSynth(synthBlocks_[idx]);
    if (!emitBlock(*bb, first) || failed_)
      return false;
    first = false;
  }
  return !failed_;
}

void BodyWalker::emitSynth(const SynthBlock &s) {
  b_.emitLabel(s.label);
  for (const SynthPhi &sp : s.phis) {
    std::vector<uint32_t> pairs;
    for (const auto &inc : sp.incoming) {
      pairs.push_back(resolveValue(inc.first));
      pairs.push_back(inc.second);
    }
    b_.emitWithId(sp.resultId, spv::OpPhi, sp.type, pairs);
  }
  if (s.isLoopHeader)
    b_.bodyInstNoResult(spv::OpLoopMerge,
                        {s.loopMerge, s.loopContinue, spv::LoopControlMaskNone});
  b_.bodyInstNoResult(spv::OpBranch, {s.branchTo});
}

uint32_t BodyWalker::succLabel(const BasicBlock *from, const BasicBlock *to) {
  auto it = redirect_.find({from, to});
  return it != redirect_.end() ? it->second : labelId_[to];
}

bool BodyWalker::emitBlock(BasicBlock &bb, bool isEntry) {
  b_.emitLabel(labelId_[&bb]);

  if (isEntry) {
    // Preload input varyings once at entry (the args->globals transform).
    for (const LoweredArg &la : li_.args) {
      if (la.kind != LoweredArg::Input)
        continue;
      valueMap_[la.arg] = b_.bodyInst(spv::OpLoad, la.pointeeType, {la.varId});
    }
  }

  emitPhis(bb);

  blockKilled_ = false;
  for (Instruction &I : bb) {
    if (isa<PHINode>(I))
      continue;
    if (I.isTerminator())
      break;
    if (!translate(I) || failed_)
      return false;
    if (blockKilled_)
      return true; // OpKill emitted; the rest of the block is unreachable
  }
  return emitTerminator(bb);
}

void BodyWalker::emitPhis(BasicBlock &bb) {
  if (loopHeaderMoved_.count(&bb))
    return; // phis relocated onto the synthetic loop header (SH)
  auto dropIt = phiDropPred_.find(&bb);
  const DenseSet<const BasicBlock *> *drop =
      dropIt != phiDropPred_.end() ? &dropIt->second : nullptr;
  for (PHINode &phi : bb.phis()) {
    uint32_t ty = tm_.mapValueType(phi.getType());
    std::vector<uint32_t> pairs;
    for (unsigned i = 0; i < phi.getNumIncomingValues(); ++i) {
      BasicBlock *ib = phi.getIncomingBlock(i);
      if (killed_.count(ib))
        continue; // killed pred terminates in OpKill; no edge to this block
      if (drop && drop->count(ib))
        continue; // moved to a synthetic merge (shared-merge resolution)
      pairs.push_back(resolveValue(phi.getIncomingValue(i)));
      auto rm = phiPredRemap_.find({&bb, ib});
      pairs.push_back(rm != phiPredRemap_.end() ? rm->second : labelId_[ib]);
    }
    auto exIt = phiExtra_.find(&phi);
    if (exIt != phiExtra_.end())
      for (const auto &pr : exIt->second) {
        pairs.push_back(pr.first);  // synthetic block's phi result
        pairs.push_back(pr.second); // synthetic block's label
      }
    b_.emitWithId(valueMap_[&phi], spv::OpPhi, ty, pairs);
  }
}

bool BodyWalker::emitTerminator(BasicBlock &bb) {
  Instruction *term = bb.getTerminator();
  if (auto *ret = dyn_cast<ReturnInst>(term))
    return handleReturn(*ret);

  if (auto *sw = dyn_cast<SwitchInst>(term)) {
    uint32_t sel = resolveValue(sw->getCondition());
    auto mit = mergeLabel_.find(&bb);
    if (mit == mergeLabel_.end()) {
      diag_.error("no merge label for switch");
      return false;
    }
    b_.bodyInstNoResult(spv::OpSelectionMerge,
                        {mit->second, spv::SelectionControlMaskNone});
    std::vector<uint32_t> ops;
    ops.push_back(sel);
    ops.push_back(succLabel(&bb, sw->getDefaultDest()));
    for (const auto &c : sw->cases()) {
      // i32 selector -> one literal word (SPIR-V literal width = operand type).
      ops.push_back(static_cast<uint32_t>(c.getCaseValue()->getZExtValue()));
      ops.push_back(succLabel(&bb, c.getCaseSuccessor()));
    }
    b_.bodyInstNoResult(spv::OpSwitch, ops);
    return !failed_;
  }

  auto *br = dyn_cast<BranchInst>(term);
  if (!br) {
    diag_.error("unsupported terminator: " +
                std::string(term->getOpcodeName()));
    return false;
  }

  if (br->isUnconditional()) {
    b_.bodyInstNoResult(spv::OpBranch, {succLabel(&bb, br->getSuccessor(0))});
    return !failed_;
  }

  uint32_t cond = resolveValue(br->getCondition());
  if (loopLatch_.count(&bb)) {
    // The loop exit test: governed by the header's OpLoopMerge, so no
    // OpSelectionMerge. succLabel reroutes {exit -> SL, header -> SH}.
    b_.bodyInstNoResult(spv::OpBranchConditional,
                        {cond, succLabel(&bb, br->getSuccessor(0)),
                         succLabel(&bb, br->getSuccessor(1))});
    return !failed_;
  }
  auto mit = mergeLabel_.find(&bb);
  if (mit == mergeLabel_.end()) {
    diag_.error("no merge label for conditional branch");
    return false;
  }
  b_.bodyInstNoResult(spv::OpSelectionMerge,
                      {mit->second, spv::SelectionControlMaskNone});
  b_.bodyInstNoResult(spv::OpBranchConditional,
                      {cond, succLabel(&bb, br->getSuccessor(0)),
                       succLabel(&bb, br->getSuccessor(1))});
  return !failed_;
}

bool BodyWalker::translate(Instruction &I) {
  switch (I.getOpcode()) {
  case Instruction::ExtractElement: {
    uint32_t ty = tm_.mapValueType(I.getType());
    uint32_t comp = resolveValue(I.getOperand(0));
    uint32_t idx = static_cast<uint32_t>(constIndex(I.getOperand(1)));
    b_.emitWithId(valueMap_[&I], spv::OpCompositeExtract, ty, {comp, idx});
    return !failed_;
  }
  case Instruction::InsertElement: {
    uint32_t ty = tm_.mapValueType(I.getType());
    uint32_t vec = resolveValue(I.getOperand(0));
    uint32_t elt = resolveValue(I.getOperand(1));
    uint32_t idx = static_cast<uint32_t>(constIndex(I.getOperand(2)));
    b_.emitWithId(valueMap_[&I], spv::OpCompositeInsert, ty, {elt, vec, idx});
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
    b_.emitWithId(valueMap_[&I], spv::OpVectorShuffle, ty, ops);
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
      diag_.error("nested insertvalue not supported");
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
    b_.emitWithId(valueMap_[&I], op, ty, {a, c});
    return !failed_;
  }
  case Instruction::FCmp: {
    auto &fc = cast<FCmpInst>(I);
    uint32_t ty = tm_.mapValueType(I.getType()); // i1 -> OpTypeBool
    uint32_t a = resolveValue(fc.getOperand(0));
    uint32_t c = resolveValue(fc.getOperand(1));
    spv::Op op;
    switch (fc.getPredicate()) {
    case CmpInst::FCMP_OEQ: op = spv::OpFOrdEqual; break;
    case CmpInst::FCMP_OGT: op = spv::OpFOrdGreaterThan; break;
    case CmpInst::FCMP_OGE: op = spv::OpFOrdGreaterThanEqual; break;
    case CmpInst::FCMP_OLT: op = spv::OpFOrdLessThan; break;
    case CmpInst::FCMP_OLE: op = spv::OpFOrdLessThanEqual; break;
    case CmpInst::FCMP_ONE: op = spv::OpFOrdNotEqual; break;
    case CmpInst::FCMP_ORD: op = spv::OpOrdered; break;
    case CmpInst::FCMP_UEQ: op = spv::OpFUnordEqual; break;
    case CmpInst::FCMP_UGT: op = spv::OpFUnordGreaterThan; break;
    case CmpInst::FCMP_UGE: op = spv::OpFUnordGreaterThanEqual; break;
    case CmpInst::FCMP_ULT: op = spv::OpFUnordLessThan; break;
    case CmpInst::FCMP_ULE: op = spv::OpFUnordLessThanEqual; break;
    case CmpInst::FCMP_UNE: op = spv::OpFUnordNotEqual; break;
    case CmpInst::FCMP_UNO: op = spv::OpUnordered; break;
    default:
      diag_.error("unsupported fcmp predicate");
      return false;
    }
    b_.emitWithId(valueMap_[&I], op, ty, {a, c});
    return !failed_;
  }
  case Instruction::Add:
  case Instruction::Sub:
  case Instruction::Mul: {
    spv::Op op = I.getOpcode() == Instruction::Add   ? spv::OpIAdd
                 : I.getOpcode() == Instruction::Sub ? spv::OpISub
                                                     : spv::OpIMul;
    uint32_t ty = tm_.mapValueType(I.getType());
    uint32_t a = resolveValue(I.getOperand(0));
    uint32_t c = resolveValue(I.getOperand(1));
    b_.emitWithId(valueMap_[&I], op, ty, {a, c});
    return !failed_;
  }
  case Instruction::ICmp: {
    auto &ic = cast<ICmpInst>(I);
    uint32_t ty = tm_.mapValueType(I.getType()); // i1 -> OpTypeBool
    uint32_t a = resolveValue(ic.getOperand(0));
    uint32_t c = resolveValue(ic.getOperand(1));
    spv::Op op;
    switch (ic.getPredicate()) {
    case CmpInst::ICMP_EQ:  op = spv::OpIEqual; break;
    case CmpInst::ICMP_NE:  op = spv::OpINotEqual; break;
    case CmpInst::ICMP_SGT: op = spv::OpSGreaterThan; break;
    case CmpInst::ICMP_SGE: op = spv::OpSGreaterThanEqual; break;
    case CmpInst::ICMP_SLT: op = spv::OpSLessThan; break;
    case CmpInst::ICMP_SLE: op = spv::OpSLessThanEqual; break;
    case CmpInst::ICMP_UGT: op = spv::OpUGreaterThan; break;
    case CmpInst::ICMP_UGE: op = spv::OpUGreaterThanEqual; break;
    case CmpInst::ICMP_ULT: op = spv::OpULessThan; break;
    case CmpInst::ICMP_ULE: op = spv::OpULessThanEqual; break;
    default:
      diag_.error("unsupported icmp predicate");
      return false;
    }
    b_.emitWithId(valueMap_[&I], op, ty, {a, c});
    return !failed_;
  }
  case Instruction::Select: {
    auto &sel = cast<SelectInst>(I);
    uint32_t cond = resolveValue(sel.getCondition());
    uint32_t tv = resolveValue(sel.getTrueValue());
    uint32_t fv = resolveValue(sel.getFalseValue());
    // SPIR-V <=1.3 forbids OpSelect on boolean operands (short-circuit `&&`/`||`
    // lower to `select i1 c, i1 a, i1 b`). Rewrite as logical ops:
    //   c ? a : b  ==  (c && a) || (!c && b).
    if (I.getType()->isIntegerTy(1)) {
      uint32_t boolTy = b_.typeBool();
      uint32_t notC = b_.bodyInst(spv::OpLogicalNot, boolTy, {cond});
      uint32_t ca = b_.bodyInst(spv::OpLogicalAnd, boolTy, {cond, tv});
      uint32_t nb = b_.bodyInst(spv::OpLogicalAnd, boolTy, {notC, fv});
      b_.emitWithId(valueMap_[&I], spv::OpLogicalOr, boolTy, {ca, nb});
      return !failed_;
    }
    uint32_t ty = tm_.mapValueType(I.getType());
    // SPIR-V <=1.3: a vector result requires a vector-of-bool condition; splat
    // a scalar i1 condition across the result's lanes.
    if (auto *vt = dyn_cast<FixedVectorType>(I.getType());
        vt && sel.getCondition()->getType()->isIntegerTy(1)) {
      uint32_t bvecTy = b_.typeVector(b_.typeBool(), vt->getNumElements());
      std::vector<uint32_t> lanes(vt->getNumElements(), cond);
      cond = b_.bodyInst(spv::OpCompositeConstruct, bvecTy, lanes);
    }
    b_.emitWithId(valueMap_[&I], spv::OpSelect, ty, {cond, tv, fv});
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
    b_.emitWithId(valueMap_[&I], spv::OpAccessChain, ptrTy, ops);
    return !failed_;
  }
  case Instruction::Load: {
    auto &ld = cast<LoadInst>(I);
    uint32_t ptr = resolveValue(ld.getPointerOperand());
    uint32_t ty = tm_.mapValueType(ld.getType());
    b_.emitWithId(valueMap_[&I], spv::OpLoad, ty, {ptr});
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
  uint32_t resultTy =
      call.getType()->isVoidTy() ? 0 : tm_.mapValueType(call.getType());

  switch (act.kind) {
  case IntrinsicAction::Discard: {
    b_.bodyInstNoResult(spv::OpKill, {});
    blockKilled_ = true;
    return !failed_;
  }
  case IntrinsicAction::ImageSample: {
    const LoweredArg *tex = li_.find(dyn_cast<Argument>(call.getArgOperand(0)));
    uint32_t si; // the OpSampledImage value to sample
    const LoweredArg *combined = nullptr;
    if (tex && tex->kind == LoweredArg::Combined) {
      // Fused sampler2D: the global already holds an OpTypeSampledImage.
      combined = tex;
      si = b_.bodyInst(spv::OpLoad, tex->pointeeType, {tex->varId});
    } else {
      const LoweredArg *smp =
          li_.find(dyn_cast<Argument>(call.getArgOperand(1)));
      if (!tex || tex->kind != LoweredArg::Texture || !smp ||
          smp->kind != LoweredArg::Sampler) {
        diag_.error("sample_texture: args are not a texture+sampler pair");
        return false;
      }
      uint32_t imgVal = b_.bodyInst(spv::OpLoad, tex->pointeeType, {tex->varId});
      uint32_t smpVal = b_.bodyInst(spv::OpLoad, smp->pointeeType, {smp->varId});
      uint32_t siTy = b_.typeSampledImage(tex->pointeeType);
      si = b_.bodyInst(spv::OpSampledImage, siTy, {imgVal, smpVal});
    }

    // Palette harden: a g_pal/g_globalPal sample is the indexed-color lookup
    // that goes black on Mali when left as a normalized `texture()` at mediump.
    // Rewrite it to integer texelFetch (the only on-device-proven form).
    if (combined && (combined->baseName == "g_pal" ||
                     combined->baseName == "g_globalPal")) {
      if (emitPaletteFetch(call, *combined, si, resultTy))
        return !failed_;
      // idiom didn't match -> already warned; fall through to a plain sample.
    }

    uint32_t coord = resolveValue(call.getArgOperand(2));
    // Plain implicit-lod sample, no optional image operands.
    b_.emitWithId(valueMap_[&call], spv::OpImageSampleImplicitLod, resultTy,
                  {si, coord});
    return !failed_;
  }
  case IntrinsicAction::ExtInst: {
    std::vector<uint32_t> ops = {glslSet_, act.extOp};
    for (Value *a : call.args())
      ops.push_back(resolveValue(a));
    b_.emitWithId(valueMap_[&call], spv::OpExtInst, resultTy, ops);
    return !failed_;
  }
  case IntrinsicAction::CoreOp: {
    // A core op that takes the call args verbatim (OpDot, OpFwidth, OpDPdx/y,
    // OpFMod, OpConvert*). Result type from the call's LLVM type.
    std::vector<uint32_t> ops;
    for (Value *a : call.args())
      ops.push_back(resolveValue(a));
    b_.emitWithId(valueMap_[&call], act.coreOp, resultTy, ops);
    return !failed_;
  }
  case IntrinsicAction::ImageQuery: {
    // air.get_{width,height}_texture_2d(texture, lod) -> OpImageQuerySizeLod;
    // the _ms variant takes no lod and uses OpImageQuerySize (MS images reject
    // QuerySizeLod). Extract the requested component (0=width, 1=height).
    const LoweredArg *tex = li_.find(dyn_cast<Argument>(call.getArgOperand(0)));
    if (!tex || (tex->kind != LoweredArg::Texture &&
                 tex->kind != LoweredArg::Combined)) {
      diag_.error("image query: arg 0 is not a texture");
      return false;
    }
    b_.addCapability(spv::CapabilityImageQuery);
    uint32_t imgVal = loadImage(*tex);
    uint32_t ivec2 = b_.typeVector(b_.typeInt(32, 0), 2);
    uint32_t size;
    if (act.multisample)
      size = b_.bodyInst(spv::OpImageQuerySize, ivec2, {imgVal});
    else {
      uint32_t lod = resolveValue(call.getArgOperand(1));
      size = b_.bodyInst(spv::OpImageQuerySizeLod, ivec2, {imgVal, lod});
    }
    b_.emitWithId(valueMap_[&call], spv::OpCompositeExtract, resultTy,
                  {size, act.component});
    return !failed_;
  }
  case IntrinsicAction::ImageFetch: {
    // air.read_texture_2d(tex, ivec2 coord, lod, _) -> OpImageFetch + Lod;
    // the _ms variant is read_texture_2d_ms(tex, coord, sample) -> + Sample.
    const LoweredArg *tex = li_.find(dyn_cast<Argument>(call.getArgOperand(0)));
    if (!tex || (tex->kind != LoweredArg::Texture &&
                 tex->kind != LoweredArg::Combined)) {
      diag_.error("read_texture: arg 0 is not a texture");
      return false;
    }
    uint32_t imgVal = loadImage(*tex);
    uint32_t coord = resolveValue(call.getArgOperand(1));
    uint32_t extra = resolveValue(call.getArgOperand(2)); // lod or sample index
    uint32_t mask = act.multisample ? spv::ImageOperandsSampleMask
                                    : spv::ImageOperandsLodMask;
    b_.emitWithId(valueMap_[&call], spv::OpImageFetch, resultTy,
                  {imgVal, coord, mask, extra});
    return !failed_;
  }
  case IntrinsicAction::NumSamples: {
    // air.get_num_samples_texture_2d_ms(tex) -> OpImageQuerySamples.
    const LoweredArg *tex = li_.find(dyn_cast<Argument>(call.getArgOperand(0)));
    if (!tex || (tex->kind != LoweredArg::Texture &&
                 tex->kind != LoweredArg::Combined)) {
      diag_.error("get_num_samples: arg 0 is not a texture");
      return false;
    }
    b_.addCapability(spv::CapabilityImageQuery);
    uint32_t imgVal = loadImage(*tex);
    b_.emitWithId(valueMap_[&call], spv::OpImageQuerySamples, resultTy, {imgVal});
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

uint32_t BodyWalker::loadImage(const LoweredArg &tex) {
  uint32_t loaded = b_.bodyInst(spv::OpLoad, tex.pointeeType, {tex.varId});
  if (tex.kind == LoweredArg::Combined)
    // The global holds an OpTypeSampledImage; extract the bare image for the
    // query/fetch op (which reject a sampled image).
    return b_.bodyInst(spv::OpImage, tex.imageType, {loaded});
  return loaded;
}

void BodyWalker::paletteShapeMiss(const LoweredArg &combined) {
  diag_.warn(
      "palette sample on '" + combined.baseName +
      "' did not match the expected normalized-index idiom "
      "(insertelement <- fmul <- fadd); emitting a plain sample, so the Mali "
      "palette harden was NOT applied (sprites may go black on device). Did "
      "the Metal shader idiom change?");
}

bool BodyWalker::emitPaletteFetch(CallInst &call, const LoweredArg &combined,
                                  uint32_t sampledImageVal, uint32_t resultTy) {
  // The indexed-color lookup the Metal compiler emits is a normalized sample:
  //   coord = insertelement(<undef, 0.5>, fmul(paletteData.x, fadd(raw, eps)), 0)
  // where `raw` is the byte index already scaled to [0,255] (idx*255). Mali
  // computes that normalized coord at fp16 mediump -> wrong texel -> discard ->
  // black sprite. The only device-proven fix is an integer texelFetch of the
  // rounded index, dropping the *paletteData.x normalize and the +eps bias:
  //   texelFetch(pal, ivec2(clamp(int(raw + 0.5), 0, textureSize(pal,0).x-1), 0), 0)
  //
  // Recover `raw` from the LLVM SSA without any text/spirv-cross dependency.
  Value *coordV = call.getArgOperand(2);
  auto *ie = dyn_cast<InsertElementInst>(coordV);
  if (!ie) {
    paletteShapeMiss(combined);
    return false;
  }
  auto *fmul = dyn_cast<BinaryOperator>(ie->getOperand(1));
  if (!fmul || fmul->getOpcode() != Instruction::FMul) {
    paletteShapeMiss(combined);
    return false;
  }
  // One fmul operand is paletteData.x (the normalize); the other is fadd(raw,eps).
  Value *raw = nullptr;
  for (Value *op : {fmul->getOperand(0), fmul->getOperand(1)}) {
    auto *fadd = dyn_cast<BinaryOperator>(op);
    if (fadd && fadd->getOpcode() == Instruction::FAdd) {
      raw = fadd->getOperand(0);
      break;
    }
  }
  if (!raw) {
    paletteShapeMiss(combined);
    return false;
  }

  // --- shape confirmed; emit the integer texelFetch ------------------------
  uint32_t floatTy = b_.typeFloat(32);
  uint32_t intTy = b_.typeInt(32, 1); // signed (texelFetch coord / textureSize)
  uint32_t ivec2Ty = b_.typeVector(intTy, 2);

  uint32_t rawId = resolveValue(raw);
  uint32_t half = b_.constFloat(floatTy, 0.5f);
  uint32_t biased = b_.bodyInst(spv::OpFAdd, floatTy, {rawId, half});
  uint32_t idx = b_.bodyInst(spv::OpConvertFToS, intTy, {biased});

  uint32_t img = b_.bodyInst(spv::OpImage, combined.imageType, {sampledImageVal});
  b_.addCapability(spv::CapabilityImageQuery);
  uint32_t lod0 = b_.constInt(intTy, 0);
  uint32_t size = b_.bodyInst(spv::OpImageQuerySizeLod, ivec2Ty, {img, lod0});
  uint32_t width = b_.bodyInst(spv::OpCompositeExtract, intTy, {size, 0});
  uint32_t one = b_.constInt(intTy, 1);
  uint32_t maxIdx = b_.bodyInst(spv::OpISub, intTy, {width, one});
  uint32_t zero = b_.constInt(intTy, 0);
  uint32_t clamped = b_.bodyInst(spv::OpExtInst, intTy,
                                 {glslSet_, GLSLstd450SClamp, idx, zero, maxIdx});
  uint32_t coordI =
      b_.bodyInst(spv::OpCompositeConstruct, ivec2Ty, {clamped, zero});
  b_.emitWithId(valueMap_[&call], spv::OpImageFetch, resultTy,
                {img, coordI, spv::ImageOperandsLodMask, lod0});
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
  if (model.stage == SpirvModule::Fragment) {
    b.addExecutionMode(fnId, spv::ExecutionModeOriginUpperLeft);
    if (li.depthReplacing)
      b.addExecutionMode(fnId, spv::ExecutionModeDepthReplacing);
  }
  b.addName(fnId, "main");

  b.emitFunctionHeader(fnId, voidTy, fnTy);
  // The structurizing walker owns all block labels (entry included).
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
