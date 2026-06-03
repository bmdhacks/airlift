#pragma once
// Validate — in-process SPIR-V validation via the vendored SPIRV-Tools.
//
// Gives fast dev feedback without shelling out; tests/run_golden.sh still runs
// the real spirv-val CLI for the authoritative gate. Validates against
// SPV_ENV_VULKAN_1_0 to match airlift's emitted dialect.
#include <cstdint>
#include <string>
#include <vector>

namespace airlift {

struct ValidationResult {
  bool ok = false;
  std::string messages; // validator diagnostics (empty when ok)
};

ValidationResult validate(const std::vector<uint32_t> &words);

} // namespace airlift
