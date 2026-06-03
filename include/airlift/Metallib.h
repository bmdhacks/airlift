#pragma once
// Metallib — unwrap a .metallib (MTLB container) into its AIR bitcode blobs.
//
// The format is documented in docs/references.md; the implementation in
// src/metallib/MetallibReader.cpp is a 1:1 port of tools/extract_metallib.py
// (the parity oracle, proven against the corpus). Each blob is plain LLVM
// bitcode -> feed to AirModule::parseBuffer.
#include <cstdint>
#include <string>
#include <vector>

namespace airlift {

struct AirBlob {
  std::string name;               // function/entry name, e.g. "fragmentMain"
  std::vector<uint8_t> bitcode;   // raw LLVM bitcode (the .air payload)
};

// Returns empty + sets `error` on failure.
std::vector<AirBlob> readMetallib(const std::string &path, std::string &error);

} // namespace airlift
