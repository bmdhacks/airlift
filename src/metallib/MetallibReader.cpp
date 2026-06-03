#include "metallib/MetallibReader.h"

namespace airlift {

std::vector<AirBlob> readMetallib(const std::string & /*path*/,
                                  std::string &error) {
  // TODO: port tools/extract_metallib.py (MTLB walk: dir @0x18, payloads @0x48,
  // NAME/MDSZ/ENDT tags). Until then, run that script to produce .air files.
  error = "MetallibReader not implemented; use tools/extract_metallib.py";
  return {};
}

} // namespace airlift
