#include "airlift/Validate.h"

#include "spirv-tools/libspirv.hpp"

namespace airlift {

ValidationResult validate(const std::vector<uint32_t> &words) {
  ValidationResult result;
  spvtools::SpirvTools tools(SPV_ENV_VULKAN_1_0);
  tools.SetMessageConsumer([&](spv_message_level_t, const char *,
                               const spv_position_t &, const char *msg) {
    if (!result.messages.empty())
      result.messages += '\n';
    result.messages += msg;
  });
  result.ok = tools.Validate(words);
  return result;
}

} // namespace airlift
