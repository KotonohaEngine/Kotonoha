#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Kirikiri {

// Chunk of a compiled TJS2100 script. Tags are four raw bytes (e.g. DATA,
// OBJS); payloads are copied verbatim as neutral bytes.
struct TjsChunk {
  std::string tag;
  std::vector<std::uint8_t> payload;
};

struct TjsCompiled {
  std::uint32_t declaredSize = 0;
  std::vector<TjsChunk> chunks;
};

// Parses the compiled script container emitted by Kirikiri's TJS2100 compiler.
// This is only the byte-format layer: encrypted XP3 payloads and DRM are not
// handled here. Pure stdlib, no engine types.
bool parseTjs2100(const std::vector<std::uint8_t> &bytes, TjsCompiled *out,
                  std::string *error);

} // namespace Kirikiri
