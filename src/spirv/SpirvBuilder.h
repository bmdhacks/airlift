#pragma once
// SpirvBuilder — a small hand-rolled SPIR-V binary word builder.
//
// SPIRV-Tools exposes no public construction API (only assemble/validate/
// optimize), so airlift emits SPIR-V words directly over the SPIRV-Headers
// enums. This builder owns:
//   * an id allocator (ids start at 1; `bound()` is one past the max),
//   * one word buffer per logical-layout section (capabilities ... functions),
//   * a dedup cache for types and constants (SPIR-V forbids duplicates),
//   * serialize(): the 5-word header + sections in spec layout order.
//
// Target: SPIR-V 1.0 / Vulkan 1.0. See docs/PLAN.md "Translation engine design".
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"

#include "spirv/unified1/spirv.hpp"

namespace airlift {

class SpirvBuilder {
public:
  SpirvBuilder() = default;

  // --- ids ------------------------------------------------------------------
  uint32_t allocId() { return bound_++; }

  // --- preamble -------------------------------------------------------------
  void addCapability(spv::Capability cap);
  // Import an ext-inst set (only "GLSL.std.450" is used); deduped, returns id.
  uint32_t importExtInstSet(llvm::StringRef name);
  void setMemoryModel(spv::AddressingModel addr, spv::MemoryModel mem);
  void addEntryPoint(spv::ExecutionModel model, uint32_t entryFn,
                     llvm::StringRef name, llvm::ArrayRef<uint32_t> interfaceIds);
  void addExecutionMode(uint32_t entryFn, spv::ExecutionMode mode,
                        llvm::ArrayRef<uint32_t> operands = {});

  // --- debug / decorations --------------------------------------------------
  void addName(uint32_t target, llvm::StringRef name);
  void addMemberName(uint32_t structType, uint32_t member, llvm::StringRef name);
  void decorate(uint32_t target, spv::Decoration dec,
                llvm::ArrayRef<uint32_t> operands = {});
  void memberDecorate(uint32_t structType, uint32_t member, spv::Decoration dec,
                      llvm::ArrayRef<uint32_t> operands = {});

  // --- types (deduped) ------------------------------------------------------
  uint32_t typeVoid();
  uint32_t typeBool();
  uint32_t typeFloat(uint32_t width = 32);
  uint32_t typeInt(uint32_t width, uint32_t signedness);
  uint32_t typeVector(uint32_t elem, uint32_t count);
  uint32_t typeMatrix(uint32_t colType, uint32_t colCount);
  uint32_t typePointer(spv::StorageClass sc, uint32_t pointee);
  uint32_t typeFunction(uint32_t ret, llvm::ArrayRef<uint32_t> params = {});
  uint32_t typeImage(uint32_t sampledType, spv::Dim dim, uint32_t depth,
                     uint32_t arrayed, uint32_t ms, uint32_t sampled,
                     spv::ImageFormat format);
  uint32_t typeSampler();
  uint32_t typeSampledImage(uint32_t imageType);
  // Struct types are NOT deduped: each carries its own Block/Offset decorations.
  uint32_t typeStruct(llvm::ArrayRef<uint32_t> members);

  // --- constants (deduped) --------------------------------------------------
  uint32_t constFloat(uint32_t floatType, float value);
  uint32_t constInt(uint32_t intType, uint32_t value);
  // OpConstantTrue/False — bool constants are NOT OpConstant (which requires a
  // scalar numeric type).
  uint32_t constBool(bool value);
  uint32_t constComposite(uint32_t type, llvm::ArrayRef<uint32_t> constituents);

  // --- globals --------------------------------------------------------------
  // OpVariable in a non-Function storage class (Input/Output/Uniform/...).
  uint32_t globalVariable(uint32_t pointerType, spv::StorageClass sc);

  // --- function body --------------------------------------------------------
  void emitFunctionHeader(uint32_t fnId, uint32_t retType, uint32_t fnType);
  uint32_t emitLabel();
  // OpLabel with a pre-allocated id (two-pass structurizer: labels are assigned
  // up front so forward branches / loop merges can reference them).
  void emitLabel(uint32_t id);
  void emitFunctionEnd();
  // Body instruction with a result <type,id>; appends [type,id,operands...].
  uint32_t bodyInst(spv::Op op, uint32_t resultType,
                    llvm::ArrayRef<uint32_t> operands);
  // Same, but with a pre-allocated result id (two-pass: a value's id may be
  // referenced by an earlier-emitted OpPhi before the value itself is emitted).
  void emitWithId(uint32_t resultId, spv::Op op, uint32_t resultType,
                  llvm::ArrayRef<uint32_t> operands);
  // Body instruction with no result (OpStore, OpReturn, ...).
  void bodyInstNoResult(spv::Op op, llvm::ArrayRef<uint32_t> operands);

  // --- output ---------------------------------------------------------------
  uint32_t bound() const { return bound_; }
  std::vector<uint32_t> serialize() const;

private:
  // Cache helper: look up `key`; if absent, allocate an id, run `emit(id)`, and
  // record it. `emit` appends the definition into typesConstsGlobals_.
  uint32_t cached(const std::string &key,
                  const std::function<void(uint32_t)> &emit);

  uint32_t bound_ = 1;

  std::vector<uint32_t> capabilities_;
  std::vector<uint32_t> extImports_;
  std::vector<uint32_t> memoryModel_;
  std::vector<uint32_t> entryPoints_;
  std::vector<uint32_t> execModes_;
  std::vector<uint32_t> debugNames_;
  std::vector<uint32_t> decorations_;
  std::vector<uint32_t> typesConstsGlobals_;
  std::vector<uint32_t> functions_;

  std::map<std::string, uint32_t> cache_;
  std::set<uint32_t> emittedCaps_; // dedup OpCapability (SPIR-V forbids dupes)
};

} // namespace airlift
