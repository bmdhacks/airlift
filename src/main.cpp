// airlift — lift Apple Metal AIR bitcode to SPIR-V.
//
// Working commands today:
//   inspect <file.air|.ll|.metallib>  dump module sig + air.* interface/intrinsics
//   extract <file.metallib> [-o dir]  unwrap the container into <name>.air blobs
// `lift` is the real translation and is not yet built — see docs/air-mapping.md.
#include <algorithm>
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

#include "build/GlslEmit.h"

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

// `airlift build <metallib|dir> <out-dir> [--validate]` — regenerate the gothic
// GLES shader corpus from the Mac .metallib build alone: lift each entry to
// SPIR-V (combined samplers + palette texelFetch), finish to GLSL ES 3.10 +
// reflection via SPIRV-Cross, bake the clip-free fallback, and write
// <key>.glsl + <key>.refl.json. Replaces tools/build_shaders.py (no Linux build).
static int cmdBuild(const std::string &in, const std::string &outDir,
                    bool doValidate) {
  namespace fs = std::filesystem;
  if (outDir.empty()) {
    errs() << "build: missing <out-dir>\n";
    return 2;
  }
  std::error_code ec;
  fs::create_directories(outDir, ec);
  if (ec) {
    errs() << "cannot create '" << outDir << "': " << ec.message() << "\n";
    return 1;
  }

  // A single .metallib, or every *.metallib in a directory.
  std::vector<std::string> libs;
  if (fs::is_directory(in)) {
    for (const auto &e : fs::directory_iterator(in))
      if (e.path().extension() == ".metallib")
        libs.push_back(e.path().string());
    std::sort(libs.begin(), libs.end());
  } else {
    libs.push_back(in);
  }
  if (libs.empty()) {
    errs() << "build: no .metallib inputs under '" << in << "'\n";
    return 1;
  }

  int translated = 0, skipped = 0, hardened = 0, failed = 0;
  for (const std::string &lib : libs) {
    // key = metallib basename without .metallib, e.g. "cutteranim_CLIP.frag".
    // It already carries the .frag/.vert stage, so it is the output filename.
    std::string key = fs::path(lib).stem().string();

    // selectionOutlines* are mac-only editor shaders (they sample editor-only
    // g_depthBuffer / g_objectIdBuffer the GLES runtime never provides) — not
    // part of the game's shader set. Skip the whole family.
    if (key.rfind("selectionOutlines", 0) == 0) {
      outs() << "skip " << key << " (mac-only editor shader)\n";
      ++skipped;
      continue;
    }

    std::string err;
    auto blobs = airlift::readMetallib(lib, err);
    if (blobs.empty()) {
      errs() << "skip " << key << ": metallib error: " << err << "\n";
      ++failed;
      continue;
    }
    // The Mina corpus is one shader entry per metallib.
    const airlift::AirBlob &blob = blobs.front();
    auto am = airlift::AirModule::parseBuffer(blob.bitcode, blob.name, err);
    if (!am) {
      errs() << "skip " << key << ": parse error: " << err << "\n";
      ++failed;
      continue;
    }

    airlift::SpirvModule mod;
    airlift::Diagnostics diag;
    airlift::LiftOptions opts;
    if (!airlift::lift(*am->module(), opts, mod, diag)) {
      errs() << "skip " << key << ": lift failed: " << diag.str();
      ++failed;
      continue;
    }
    // Non-fatal warnings (e.g. a palette idiom that didn't match the peephole).
    if (!diag.messages().empty())
      errs() << key << ": " << diag.str();

    if (doValidate) {
      auto vr = airlift::validate(mod.words);
      if (!vr.ok) {
        errs() << "skip " << key << ": spirv-val: " << vr.messages << "\n";
        ++failed;
        continue;
      }
    }

    airlift::GlslResult g = airlift::emitGlslEs310(mod.words);
    if (!g.ok) {
      outs() << "skip " << key << " (GLSL ES unsupported: " << g.err << ")\n";
      ++skipped;
      continue;
    }
    // Raw airlift output: the only semantic change vs the Metal source is the
    // palette texelFetch harden (a Mali correctness fix). No clip bake — the old
    // hand-patched corpus's clip strips were blind stabs at the still-open freeze
    // and aren't worth reproducing; we evaluate airlift's faithful clip as-is.
    if (g.glsl.find("texelFetch(g_pal") != std::string::npos ||
        g.glsl.find("texelFetch(g_globalPal") != std::string::npos)
      ++hardened;
    if (!g.glsl.empty() && g.glsl.back() != '\n')
      g.glsl.push_back('\n');

    auto writeFile = [&](const std::string &path,
                         const std::string &data) -> bool {
      std::ofstream os(path, std::ios::binary);
      os.write(data.data(), static_cast<std::streamsize>(data.size()));
      os.close();
      if (!os) {
        errs() << "write failed '" << path << "'\n";
        return false;
      }
      return true;
    };
    std::string base = (fs::path(outDir) / key).string();
    if (!writeFile(base + ".glsl", g.glsl) ||
        !writeFile(base + ".refl.json", g.reflJson)) {
      ++failed;
      continue;
    }
    ++translated;
  }

  outs() << "\nairlift build: " << translated << " translated, " << skipped
         << " skipped (mac-only / ES-incompatible), " << failed << " failed; "
         << hardened << " palette-hardened\n";
  return failed ? 1 : 0;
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
            "                                             translate one shader to SPIR-V\n"
            "  airlift build   <metallib|dir> <out-dir> [--validate]\n"
            "                                             regenerate the GLSL ES shader corpus\n";
  return 2;
}

// Value of the first positional arg in argv[start..argc) that isn't a flag.
static std::string positional(int argc, char **argv, int start) {
  for (int i = start; i < argc; ++i)
    if (argv[i][0] != '-')
      return argv[i];
  return {};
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
  if (cmd == "build")
    return cmdBuild(argv[2], positional(argc, argv, 3),
                    hasFlag(argc, argv, 3, "--validate"));
  return usage();
}
