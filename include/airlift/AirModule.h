#pragma once
// AirModule — owns an LLVM context + a parsed AIR module.
//
// AIR is LLVM bitcode (Apple's shader IR). parse() accepts either raw .air
// bitcode or .ll text (both go through LLVM's IR reader). The shader interface
// lives in the module's !air.fragment / !air.vertex named metadata; a future
// AirInterface model should decode that (see docs/air-mapping.md, Table 2).
#include <cstdint>
#include <memory>
#include <string>

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"

namespace llvm {
class Module;
class LLVMContext;
} // namespace llvm

namespace airlift {

class AirModule {
public:
  // Parse from a file path (.air bitcode or .ll text). Returns nullptr on
  // failure, with a message in `error`.
  static std::unique_ptr<AirModule> parse(const std::string &path,
                                          std::string &error);

  // Parse raw AIR bitcode held in memory (e.g. a blob from readMetallib).
  // `name` labels the module/diagnostics. Returns nullptr on failure.
  static std::unique_ptr<AirModule> parseBuffer(llvm::ArrayRef<uint8_t> bitcode,
                                                llvm::StringRef name,
                                                std::string &error);
  ~AirModule();

  llvm::Module *module() const { return module_.get(); }

private:
  AirModule();
  std::unique_ptr<llvm::LLVMContext> ctx_;
  std::unique_ptr<llvm::Module> module_;
};

} // namespace airlift
