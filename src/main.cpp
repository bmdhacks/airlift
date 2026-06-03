// airlift — lift Apple Metal AIR bitcode to SPIR-V.
//
// Working commands today:
//   inspect <file.air|.ll|.metallib>  dump module sig + air.* interface/intrinsics
//   extract <file.metallib> [-o dir]  unwrap the container into <name>.air blobs
// `lift` is the real translation and is not yet built — see docs/air-mapping.md.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "airlift/AirModule.h"
#include "airlift/Lift.h"
#include "airlift/Metallib.h"
#include "airlift/Validate.h"

#include "llvm/IR/Function.h"
#include "llvm/IR/Metadata.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

// Dump one parsed AIR module: signatures, air.* interface metadata, intrinsics.
static void dumpModule(Module &M) {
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
}

static bool endsWith(const std::string &s, const char *suf) {
  return StringRef(s).ends_with(suf);
}

static int cmdInspect(const std::string &path) {
  std::string err;
  if (endsWith(path, ".metallib")) {
    auto blobs = airlift::readMetallib(path, err);
    if (blobs.empty()) {
      errs() << "metallib error: " << err << "\n";
      return 1;
    }
    for (size_t i = 0; i < blobs.size(); ++i) {
      if (blobs.size() > 1)
        outs() << "=== entry " << i << ": " << blobs[i].name << " ===\n";
      auto am = airlift::AirModule::parseBuffer(blobs[i].bitcode, blobs[i].name, err);
      if (!am) {
        errs() << "parse error (" << blobs[i].name << "): " << err << "\n";
        return 1;
      }
      dumpModule(*am->module());
    }
    return 0;
  }

  auto am = airlift::AirModule::parse(path, err);
  if (!am) {
    errs() << "parse error: " << err << "\n";
    return 1;
  }
  dumpModule(*am->module());
  return 0;
}

static int cmdExtract(const std::string &path, std::string outDir) {
  std::string err;
  auto blobs = airlift::readMetallib(path, err);
  if (blobs.empty()) {
    errs() << "metallib error: " << err << "\n";
    return 1;
  }
  namespace fs = std::filesystem;
  if (outDir.empty())
    outDir = fs::absolute(path).parent_path().string(); // next to input, like the Python
  std::error_code ec;
  fs::create_directories(outDir, ec);
  if (ec) {
    errs() << "cannot create output dir '" << outDir << "': " << ec.message() << "\n";
    return 1;
  }

  for (const airlift::AirBlob &b : blobs) {
    std::string outPath = (fs::path(outDir) / (b.name + ".air")).string();
    std::ofstream os(outPath, std::ios::binary);
    if (!os) {
      errs() << "cannot write '" << outPath << "'\n";
      return 1;
    }
    os.write(reinterpret_cast<const char *>(b.bitcode.data()),
             static_cast<std::streamsize>(b.bitcode.size()));
    os.close();
    if (!os) {
      errs() << "write failed for '" << outPath << "'\n";
      return 1;
    }
    outs() << format("%-32s %6zu bytes  -> ", b.name.c_str(), b.bitcode.size())
           << outPath << "\n";
  }
  return 0;
}

static int cmdLift(const std::string &in, const std::string &out,
                   bool doValidate) {
  if (out.empty()) {
    errs() << "lift: missing -o <out.spv>\n";
    return 2;
  }
  std::string err;
  auto am = airlift::AirModule::parse(in, err);
  if (!am) {
    errs() << "parse error: " << err << "\n";
    return 1;
  }

  airlift::SpirvModule mod;
  airlift::Diagnostics diag;
  airlift::LiftOptions opts;
  if (!airlift::lift(*am->module(), opts, mod, diag)) {
    errs() << diag.str();
    return 1;
  }
  // Surface any non-fatal warnings.
  if (!diag.messages().empty())
    errs() << diag.str();

  if (doValidate) {
    auto vr = airlift::validate(mod.words);
    if (!vr.ok) {
      errs() << "spirv-val (in-process) failed:\n" << vr.messages << "\n";
      return 1;
    }
  }

  // SPIR-V words are written as raw little-endian (native on this host); the
  // 0x07230203 magic lands as the canonical on-disk byte order spirv-val expects.
  std::ofstream os(out, std::ios::binary);
  if (!os) {
    errs() << "cannot write '" << out << "'\n";
    return 1;
  }
  os.write(reinterpret_cast<const char *>(mod.words.data()),
           static_cast<std::streamsize>(mod.words.size() * sizeof(uint32_t)));
  os.close();
  if (!os) {
    errs() << "write failed for '" << out << "'\n";
    return 1;
  }
  return 0;
}

// Does argv[start..argc) contain a bare `flag`?
static bool hasFlag(int argc, char **argv, int start, const char *flag) {
  for (int i = start; i < argc; ++i)
    if (std::string(argv[i]) == flag)
      return true;
  return false;
}

static int usage() {
  errs() << "airlift — lift Apple Metal AIR bitcode to SPIR-V\n\n"
            "usage:\n"
            "  airlift inspect <file.air|.ll|.metallib>   dump AIR module + air.* interface\n"
            "  airlift extract <file.metallib> [-o dir]   unwrap container into <name>.air blobs\n"
            "  airlift lift    <file.air|.ll> -o <out.spv> [--validate]\n"
            "                                             translate one shader to SPIR-V\n";
  return 2;
}

// Tiny helper: value of `-o` if present in argv[start..argc).
static std::string optDashO(int argc, char **argv, int start) {
  for (int i = start; i + 1 < argc; ++i)
    if (std::string(argv[i]) == "-o")
      return argv[i + 1];
  return {};
}

int main(int argc, char **argv) {
  if (argc < 3)
    return usage();
  std::string cmd = argv[1];
  if (cmd == "inspect")
    return cmdInspect(argv[2]);
  if (cmd == "extract")
    return cmdExtract(argv[2], optDashO(argc, argv, 3));
  if (cmd == "lift")
    return cmdLift(argv[2], optDashO(argc, argv, 3),
                   hasFlag(argc, argv, 3, "--validate"));
  return usage();
}
