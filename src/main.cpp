// airlift — lift Apple Metal AIR bitcode to SPIR-V.
//
// `inspect` works today: it parses an AIR module (.air bitcode or .ll text) and
// dumps the function signatures, the air.* interface metadata, and the air.*
// intrinsics referenced. `lift` is the real translation and is not yet built —
// see docs/air-mapping.md for the spec it must implement.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "airlift/AirModule.h"
#include "airlift/Metallib.h"
#include "spirv/Translator.h"

#include "llvm/IR/Function.h"
#include "llvm/IR/Metadata.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

static int cmdInspect(const std::string &path) {
  std::string err;
  auto am = airlift::AirModule::parse(path, err);
  if (!am) {
    errs() << "parse error: " << err << "\n";
    return 1;
  }
  Module &M = *am->module();
  outs() << "module : " << M.getModuleIdentifier() << "\n";
  outs() << "triple : " << M.getTargetTriple() << "\n";

  outs() << "\nfunction definitions:\n";
  for (Function &F : M) {
    if (F.isDeclaration())
      continue;
    outs() << "  " << F.getName() << " : ";
    F.getFunctionType()->print(outs());
    outs() << "\n";
  }

  outs() << "\nair.* named metadata (the interface model):\n";
  for (NamedMDNode &NMD : M.named_metadata()) {
    StringRef n = NMD.getName();
    if (!n.starts_with("air."))
      continue;
    outs() << "  !" << n << "  (" << NMD.getNumOperands() << " operand[s])\n";
  }

  std::map<std::string, unsigned> intrinsics;
  for (Function &F : M)
    if (F.isDeclaration() && F.getName().starts_with("air."))
      intrinsics[F.getName().str()] = F.getNumUses();
  outs() << "\nair.* intrinsics referenced:\n";
  for (auto &kv : intrinsics)
    outs() << "  " << kv.first << "  (" << kv.second << " use[s])\n";

  return 0;
}

static int cmdLift(const std::string &in, const std::string &out) {
  std::string err;
  auto am = airlift::AirModule::parse(in, err);
  if (!am) {
    errs() << "parse error: " << err << "\n";
    return 1;
  }
  std::vector<uint32_t> spirv;
  if (!airlift::translateToSpirv(*am->module(), spirv, err)) {
    errs() << "lift: " << err << "\n";
    return 1;
  }
  (void)out; // TODO: write `spirv` words to `out`
  return 0;
}

static int usage() {
  errs() << "airlift — lift Apple Metal AIR bitcode to SPIR-V\n\n"
            "usage:\n"
            "  airlift inspect <file.air|file.ll>      dump AIR module + air.* interface\n"
            "  airlift lift <file.air> -o <out.spv>    translate to SPIR-V (NOT YET IMPLEMENTED)\n";
  return 2;
}

int main(int argc, char **argv) {
  if (argc < 3)
    return usage();
  std::string cmd = argv[1];
  if (cmd == "inspect")
    return cmdInspect(argv[2]);
  if (cmd == "lift") {
    std::string in = argv[2], out;
    for (int i = 3; i + 1 < argc; ++i)
      if (std::string(argv[i]) == "-o")
        out = argv[i + 1];
    return cmdLift(in, out);
  }
  return usage();
}
