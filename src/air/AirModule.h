#pragma once
// AirModule — owns an LLVM context + a parsed AIR module.
//
// AIR is LLVM bitcode (Apple's shader IR). parse() accepts either raw .air
// bitcode or .ll text (both go through LLVM's IR reader). The shader interface
// lives in the module's !air.fragment / !air.vertex named metadata; a future
// AirInterface model should decode that (see docs/air-mapping.md, Table 2).
#include <memory>
#include <string>

namespace llvm {
class Module;
class LLVMContext;
} // namespace llvm

namespace airlift {

class AirModule {
public:
  // Returns nullptr on failure, with a message in `error`.
  static std::unique_ptr<AirModule> parse(const std::string &path,
                                          std::string &error);
  ~AirModule();

  llvm::Module *module() const { return module_.get(); }

private:
  AirModule();
  std::unique_ptr<llvm::LLVMContext> ctx_;
  std::unique_ptr<llvm::Module> module_;
};

} // namespace airlift
