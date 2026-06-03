#include "airlift/AirModule.h"

#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/raw_ostream.h"

namespace airlift {

AirModule::AirModule() = default;
AirModule::~AirModule() = default;

std::unique_ptr<AirModule> AirModule::parse(const std::string &path,
                                            std::string &error) {
  auto am = std::unique_ptr<AirModule>(new AirModule());
  am->ctx_ = std::make_unique<llvm::LLVMContext>();

  llvm::SMDiagnostic diag;
  am->module_ = llvm::parseIRFile(path, diag, *am->ctx_);
  if (!am->module_) {
    std::string s;
    llvm::raw_string_ostream os(s);
    diag.print("airlift", os);
    error = os.str();
    return nullptr;
  }
  return am;
}

} // namespace airlift
