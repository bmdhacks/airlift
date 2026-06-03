#include "airlift/AirModule.h"

#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/raw_ostream.h"

namespace airlift {

AirModule::AirModule() = default;
AirModule::~AirModule() = default;

namespace {
// Render an LLVM parse diagnostic into `error`.
void diagToString(const llvm::SMDiagnostic &diag, std::string &error) {
  std::string s;
  llvm::raw_string_ostream os(s);
  diag.print("airlift", os);
  error = os.str();
}
} // namespace

std::unique_ptr<AirModule> AirModule::parse(const std::string &path,
                                            std::string &error) {
  auto am = std::unique_ptr<AirModule>(new AirModule());
  am->ctx_ = std::make_unique<llvm::LLVMContext>();

  llvm::SMDiagnostic diag;
  am->module_ = llvm::parseIRFile(path, diag, *am->ctx_);
  if (!am->module_) {
    diagToString(diag, error);
    return nullptr;
  }
  return am;
}

std::unique_ptr<AirModule> AirModule::parseBuffer(llvm::ArrayRef<uint8_t> bitcode,
                                                  llvm::StringRef name,
                                                  std::string &error) {
  auto am = std::unique_ptr<AirModule>(new AirModule());
  am->ctx_ = std::make_unique<llvm::LLVMContext>();

  llvm::StringRef bytes(reinterpret_cast<const char *>(bitcode.data()),
                        bitcode.size());
  llvm::MemoryBufferRef buf(bytes, name);

  llvm::SMDiagnostic diag;
  am->module_ = llvm::parseIR(buf, diag, *am->ctx_);
  if (!am->module_) {
    diagToString(diag, error);
    return nullptr;
  }
  return am;
}

} // namespace airlift
