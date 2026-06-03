#include "airlift/Metallib.h"

// Native port of tools/extract_metallib.py — the proven parity oracle. The MTLB
// container layout (magic, dir @0x18, payloads @0x48, NAME/MDSZ/ENDT TLV tags)
// is documented in docs/references.md; this walk is kept 1:1 with the Python so
// tests/check_extract.sh can byte-compare the two extractors across the corpus.
#include <cstring>

#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"

namespace airlift {

namespace {

// Little-endian scalar reads, bounds-checked. The corpus is LE (air64 / x86_64
// hosts), matching the Python struct '<H'/'<I'. On overrun, set `ok=false` and
// return 0 so the caller can abort with a clean error rather than read OOB.
uint16_t u16(llvm::StringRef d, size_t off, bool &ok) {
  if (off + 2 > d.size()) {
    ok = false;
    return 0;
  }
  uint16_t v;
  std::memcpy(&v, d.data() + off, 2); // host is LE; no byteswap needed
  return v;
}

uint32_t u32(llvm::StringRef d, size_t off, bool &ok) {
  if (off + 4 > d.size()) {
    ok = false;
    return 0;
  }
  uint32_t v;
  std::memcpy(&v, d.data() + off, 4);
  return v;
}

} // namespace

std::vector<AirBlob> readMetallib(const std::string &path, std::string &error) {
  auto bufOr = llvm::MemoryBuffer::getFile(path, /*IsText=*/false);
  if (!bufOr) {
    error = "cannot read '" + path + "': " + bufOr.getError().message();
    return {};
  }
  llvm::StringRef data = (*bufOr)->getBuffer();

  if (data.size() < 4 || data.substr(0, 4) != "MTLB") {
    error = "not a metallib (missing MTLB magic)";
    return {};
  }

  bool ok = true;
  uint32_t dirOff = u32(data, 0x18, ok);     // directory / contents table
  uint32_t payloadOff = u32(data, 0x48, ok); // first payload; blobs concatenated
  uint32_t numEntries = u32(data, dirOff, ok);
  if (!ok) {
    error = "truncated metallib header";
    return {};
  }

  // Walk the directory: per entry, skip the u32 entry_size then read TLV tags
  // until ENDT. NAME -> entry name (null-terminated), MDSZ -> payload size.
  struct Entry {
    std::string name;
    uint32_t size = 0;
    bool hasName = false, hasSize = false;
  };
  std::vector<Entry> entries;
  entries.reserve(numEntries);

  size_t cur = static_cast<size_t>(dirOff) + 4;
  for (uint32_t i = 0; i < numEntries; ++i) {
    cur += 4; // u32 entry_size (unused; we walk the tags instead)
    Entry e;
    while (true) {
      if (cur + 4 > data.size()) {
        error = "truncated metallib directory";
        return {};
      }
      llvm::StringRef tag = data.substr(cur, 4);
      if (tag == "ENDT") { // terminator: no length field
        cur += 4;
        break;
      }
      uint16_t tagLen = u16(data, cur + 4, ok);
      size_t body = cur + 6;
      if (!ok || body + tagLen > data.size()) {
        error = "truncated metallib tag";
        return {};
      }
      if (tag == "NAME") {
        // tagLen includes the trailing NUL; drop it.
        e.name = data.substr(body, tagLen ? tagLen - 1 : 0).str();
        e.hasName = true;
      } else if (tag == "MDSZ") {
        e.size = u32(data, body, ok);
        e.hasSize = true;
      }
      cur += 6 + tagLen;
    }
    if (!e.hasName || !e.hasSize) {
      error = "entry missing NAME/MDSZ tag";
      return {};
    }
    entries.push_back(std::move(e));
  }

  // Slice the concatenated payloads in directory order.
  std::vector<AirBlob> out;
  out.reserve(entries.size());
  size_t off = payloadOff;
  for (const Entry &e : entries) {
    if (off + e.size > data.size()) {
      error = "metallib payload extends past end of file";
      return {};
    }
    llvm::StringRef blob = data.substr(off, e.size);
    out.push_back({e.name, std::vector<uint8_t>(blob.bytes_begin(), blob.bytes_end())});
    off += e.size;
  }
  return out;
}

} // namespace airlift
