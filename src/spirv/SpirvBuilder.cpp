#include "spirv/SpirvBuilder.h"

#include <cstring>

namespace airlift {

namespace {

// Encode one instruction into `sec`: the opcode word carries the total word
// count (including itself) in the high 16 bits, then the operand words follow.
void emitInst(std::vector<uint32_t> &sec, spv::Op op,
              llvm::ArrayRef<uint32_t> operands) {
  sec.push_back((static_cast<uint32_t>(operands.size() + 1) << 16) |
                static_cast<uint32_t>(op));
  sec.insert(sec.end(), operands.begin(), operands.end());
}

// Append a SPIR-V literal string: UTF-8, NUL-terminated, zero-padded up to a
// 4-byte word boundary, packed little-endian (first char in the low byte). A
// length that is an exact multiple of 4 still gets a full trailing NUL word.
void appendString(std::vector<uint32_t> &words, llvm::StringRef s) {
  size_t n = s.size();
  size_t wordCount = n / 4 + 1; // +1 guarantees at least one terminating NUL
  for (size_t w = 0; w < wordCount; ++w) {
    uint32_t word = 0;
    for (size_t b = 0; b < 4; ++b) {
      size_t idx = w * 4 + b;
      if (idx < n)
        word |= static_cast<uint32_t>(static_cast<unsigned char>(s[idx]))
                << (8 * b);
    }
    words.push_back(word);
  }
}

} // namespace

uint32_t SpirvBuilder::cached(const std::string &key,
                              const std::function<void(uint32_t)> &emit) {
  auto it = cache_.find(key);
  if (it != cache_.end())
    return it->second;
  uint32_t id = allocId();
  emit(id);
  cache_[key] = id;
  return id;
}

// --- preamble ---------------------------------------------------------------

void SpirvBuilder::addCapability(spv::Capability cap) {
  // Idempotent: a capability may be requested from several call sites (e.g.
  // ImageQuery per image-query intrinsic); SPIR-V forbids duplicate OpCapability.
  if (!emittedCaps_.insert(static_cast<uint32_t>(cap)).second)
    return;
  emitInst(capabilities_, spv::OpCapability, {static_cast<uint32_t>(cap)});
}

uint32_t SpirvBuilder::importExtInstSet(llvm::StringRef name) {
  return cached("extset:" + name.str(), [&](uint32_t id) {
    std::vector<uint32_t> ops = {id};
    appendString(ops, name);
    emitInst(extImports_, spv::OpExtInstImport, ops);
  });
}

void SpirvBuilder::setMemoryModel(spv::AddressingModel addr,
                                  spv::MemoryModel mem) {
  emitInst(memoryModel_, spv::OpMemoryModel,
           {static_cast<uint32_t>(addr), static_cast<uint32_t>(mem)});
}

void SpirvBuilder::addEntryPoint(spv::ExecutionModel model, uint32_t entryFn,
                                 llvm::StringRef name,
                                 llvm::ArrayRef<uint32_t> interfaceIds) {
  std::vector<uint32_t> ops = {static_cast<uint32_t>(model), entryFn};
  appendString(ops, name);
  ops.insert(ops.end(), interfaceIds.begin(), interfaceIds.end());
  emitInst(entryPoints_, spv::OpEntryPoint, ops);
}

void SpirvBuilder::addExecutionMode(uint32_t entryFn, spv::ExecutionMode mode,
                                    llvm::ArrayRef<uint32_t> operands) {
  std::vector<uint32_t> ops = {entryFn, static_cast<uint32_t>(mode)};
  ops.insert(ops.end(), operands.begin(), operands.end());
  emitInst(execModes_, spv::OpExecutionMode, ops);
}

// --- debug / decorations -----------------------------------------------------

void SpirvBuilder::addName(uint32_t target, llvm::StringRef name) {
  std::vector<uint32_t> ops = {target};
  appendString(ops, name);
  emitInst(debugNames_, spv::OpName, ops);
}

void SpirvBuilder::addMemberName(uint32_t structType, uint32_t member,
                                 llvm::StringRef name) {
  std::vector<uint32_t> ops = {structType, member};
  appendString(ops, name);
  emitInst(debugNames_, spv::OpMemberName, ops);
}

void SpirvBuilder::decorate(uint32_t target, spv::Decoration dec,
                            llvm::ArrayRef<uint32_t> operands) {
  std::vector<uint32_t> ops = {target, static_cast<uint32_t>(dec)};
  ops.insert(ops.end(), operands.begin(), operands.end());
  emitInst(decorations_, spv::OpDecorate, ops);
}

void SpirvBuilder::memberDecorate(uint32_t structType, uint32_t member,
                                  spv::Decoration dec,
                                  llvm::ArrayRef<uint32_t> operands) {
  std::vector<uint32_t> ops = {structType, member, static_cast<uint32_t>(dec)};
  ops.insert(ops.end(), operands.begin(), operands.end());
  emitInst(decorations_, spv::OpMemberDecorate, ops);
}

// --- types -------------------------------------------------------------------

uint32_t SpirvBuilder::typeVoid() {
  return cached("void", [&](uint32_t id) {
    emitInst(typesConstsGlobals_, spv::OpTypeVoid, {id});
  });
}

uint32_t SpirvBuilder::typeBool() {
  return cached("bool", [&](uint32_t id) {
    emitInst(typesConstsGlobals_, spv::OpTypeBool, {id});
  });
}

uint32_t SpirvBuilder::typeFloat(uint32_t width) {
  return cached("f" + std::to_string(width), [&](uint32_t id) {
    emitInst(typesConstsGlobals_, spv::OpTypeFloat, {id, width});
  });
}

uint32_t SpirvBuilder::typeInt(uint32_t width, uint32_t signedness) {
  return cached("i" + std::to_string(width) + ":" + std::to_string(signedness),
                [&](uint32_t id) {
                  emitInst(typesConstsGlobals_, spv::OpTypeInt,
                           {id, width, signedness});
                });
}

uint32_t SpirvBuilder::typeVector(uint32_t elem, uint32_t count) {
  return cached("vec:" + std::to_string(elem) + ":" + std::to_string(count),
                [&](uint32_t id) {
                  emitInst(typesConstsGlobals_, spv::OpTypeVector,
                           {id, elem, count});
                });
}

uint32_t SpirvBuilder::typeMatrix(uint32_t colType, uint32_t colCount) {
  return cached("mat:" + std::to_string(colType) + ":" +
                    std::to_string(colCount),
                [&](uint32_t id) {
                  emitInst(typesConstsGlobals_, spv::OpTypeMatrix,
                           {id, colType, colCount});
                });
}

uint32_t SpirvBuilder::typePointer(spv::StorageClass sc, uint32_t pointee) {
  return cached("ptr:" + std::to_string(static_cast<uint32_t>(sc)) + ":" +
                    std::to_string(pointee),
                [&](uint32_t id) {
                  emitInst(typesConstsGlobals_, spv::OpTypePointer,
                           {id, static_cast<uint32_t>(sc), pointee});
                });
}

uint32_t SpirvBuilder::typeFunction(uint32_t ret,
                                    llvm::ArrayRef<uint32_t> params) {
  std::string key = "fn:" + std::to_string(ret);
  for (uint32_t p : params)
    key += ":" + std::to_string(p);
  return cached(key, [&](uint32_t id) {
    std::vector<uint32_t> ops = {id, ret};
    ops.insert(ops.end(), params.begin(), params.end());
    emitInst(typesConstsGlobals_, spv::OpTypeFunction, ops);
  });
}

uint32_t SpirvBuilder::typeImage(uint32_t sampledType, spv::Dim dim,
                                 uint32_t depth, uint32_t arrayed, uint32_t ms,
                                 uint32_t sampled, spv::ImageFormat format) {
  std::string key = "img:" + std::to_string(sampledType) + ":" +
                    std::to_string(static_cast<uint32_t>(dim)) + ":" +
                    std::to_string(depth) + ":" + std::to_string(arrayed) +
                    ":" + std::to_string(ms) + ":" + std::to_string(sampled) +
                    ":" + std::to_string(static_cast<uint32_t>(format));
  return cached(key, [&](uint32_t id) {
    emitInst(typesConstsGlobals_, spv::OpTypeImage,
             {id, sampledType, static_cast<uint32_t>(dim), depth, arrayed, ms,
              sampled, static_cast<uint32_t>(format)});
  });
}

uint32_t SpirvBuilder::typeSampler() {
  return cached("sampler", [&](uint32_t id) {
    emitInst(typesConstsGlobals_, spv::OpTypeSampler, {id});
  });
}

uint32_t SpirvBuilder::typeSampledImage(uint32_t imageType) {
  return cached("sampledimg:" + std::to_string(imageType), [&](uint32_t id) {
    emitInst(typesConstsGlobals_, spv::OpTypeSampledImage, {id, imageType});
  });
}

uint32_t SpirvBuilder::typeStruct(llvm::ArrayRef<uint32_t> members) {
  // Not deduped: distinct UBO blocks carry distinct Block/Offset decorations.
  uint32_t id = allocId();
  std::vector<uint32_t> ops = {id};
  ops.insert(ops.end(), members.begin(), members.end());
  emitInst(typesConstsGlobals_, spv::OpTypeStruct, ops);
  return id;
}

// --- constants ---------------------------------------------------------------

uint32_t SpirvBuilder::constFloat(uint32_t floatType, float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, 4);
  return cached("cf:" + std::to_string(floatType) + ":" + std::to_string(bits),
                [&](uint32_t id) {
                  emitInst(typesConstsGlobals_, spv::OpConstant,
                           {floatType, id, bits});
                });
}

uint32_t SpirvBuilder::constInt(uint32_t intType, uint32_t value) {
  return cached("ci:" + std::to_string(intType) + ":" + std::to_string(value),
                [&](uint32_t id) {
                  emitInst(typesConstsGlobals_, spv::OpConstant,
                           {intType, id, value});
                });
}

uint32_t SpirvBuilder::constBool(bool value) {
  uint32_t boolTy = typeBool();
  return cached(value ? "ctrue" : "cfalse", [&](uint32_t id) {
    emitInst(typesConstsGlobals_,
             value ? spv::OpConstantTrue : spv::OpConstantFalse, {boolTy, id});
  });
}

uint32_t SpirvBuilder::constComposite(uint32_t type,
                                      llvm::ArrayRef<uint32_t> constituents) {
  std::string key = "cc:" + std::to_string(type);
  for (uint32_t c : constituents)
    key += ":" + std::to_string(c);
  return cached(key, [&](uint32_t id) {
    std::vector<uint32_t> ops = {type, id};
    ops.insert(ops.end(), constituents.begin(), constituents.end());
    emitInst(typesConstsGlobals_, spv::OpConstantComposite, ops);
  });
}

// --- globals -----------------------------------------------------------------

uint32_t SpirvBuilder::globalVariable(uint32_t pointerType,
                                      spv::StorageClass sc) {
  uint32_t id = allocId();
  emitInst(typesConstsGlobals_, spv::OpVariable,
           {pointerType, id, static_cast<uint32_t>(sc)});
  return id;
}

// --- function body -----------------------------------------------------------

void SpirvBuilder::emitFunctionHeader(uint32_t fnId, uint32_t retType,
                                      uint32_t fnType) {
  emitInst(functions_, spv::OpFunction,
           {retType, fnId, static_cast<uint32_t>(spv::FunctionControlMaskNone),
            fnType});
}

uint32_t SpirvBuilder::emitLabel() {
  uint32_t id = allocId();
  emitInst(functions_, spv::OpLabel, {id});
  return id;
}

void SpirvBuilder::emitLabel(uint32_t id) {
  emitInst(functions_, spv::OpLabel, {id});
}

void SpirvBuilder::emitFunctionEnd() {
  emitInst(functions_, spv::OpFunctionEnd, {});
}

uint32_t SpirvBuilder::bodyInst(spv::Op op, uint32_t resultType,
                                llvm::ArrayRef<uint32_t> operands) {
  uint32_t id = allocId();
  emitWithId(id, op, resultType, operands);
  return id;
}

void SpirvBuilder::emitWithId(uint32_t resultId, spv::Op op,
                              uint32_t resultType,
                              llvm::ArrayRef<uint32_t> operands) {
  std::vector<uint32_t> ops = {resultType, resultId};
  ops.insert(ops.end(), operands.begin(), operands.end());
  emitInst(functions_, op, ops);
}

void SpirvBuilder::bodyInstNoResult(spv::Op op,
                                    llvm::ArrayRef<uint32_t> operands) {
  emitInst(functions_, op, operands);
}

// --- output ------------------------------------------------------------------

std::vector<uint32_t> SpirvBuilder::serialize() const {
  std::vector<uint32_t> out;
  out.push_back(spv::MagicNumber);   // 0x07230203
  out.push_back(0x00010000);         // version 1.0 (major<<16 | minor<<8)
  out.push_back(0);                  // generator magic (unregistered)
  out.push_back(bound_);             // id bound
  out.push_back(0);                  // schema (reserved)

  auto append = [&](const std::vector<uint32_t> &sec) {
    out.insert(out.end(), sec.begin(), sec.end());
  };
  append(capabilities_);
  // (no OpExtension needed)
  append(extImports_);
  append(memoryModel_);
  append(entryPoints_);
  append(execModes_);
  append(debugNames_);
  append(decorations_);
  append(typesConstsGlobals_);
  append(functions_);
  return out;
}

} // namespace airlift
