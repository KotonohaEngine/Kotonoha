#include <RealLive/SaveCodec.hpp>

#include <algorithm>
#include <cstddef>

namespace RealLive {
namespace {

std::uint32_t u32(const std::vector<std::uint8_t> &b, std::size_t p) {
  return std::uint32_t(b[p]) | (std::uint32_t(b[p + 1]) << 8) |
         (std::uint32_t(b[p + 2]) << 16) | (std::uint32_t(b[p + 3]) << 24);
}

std::uint16_t u16(const std::vector<std::uint8_t> &b, std::size_t p) {
  return std::uint16_t(b[p] | (b[p + 1] << 8));
}

bool fail(std::string *error, const char *message) {
  if (error)
    *error = message;
  return false;
}

} // namespace

bool parseAvgSaveHeader(const std::vector<std::uint8_t> &bytes,
                        AvgSaveHeader *out, std::string *error) {
  if (!out)
    return fail(error, "RealLive save: missing output");
  if (bytes.size() < 0x38)
    return fail(error, "RealLive save: truncated header");
  out->sectionBytes = u32(bytes, 0);
  out->marker = u32(bytes, 4);
  if (out->marker != 0x2712u)
    return fail(error, "RealLive save: unexpected marker");
  out->version = u16(bytes, 8);
  for (std::size_t i = 0; i < out->fields.size(); ++i)
    out->fields[i] = u16(bytes, 0x0a + 2 * i);
  std::string name;
  for (std::size_t i = 0; i < 32; ++i) {
    const auto ch = bytes[0x18 + i];
    if (ch == 0)
      break;
    if (ch < 0x20 || ch > 0x7e)
      return fail(error, "RealLive save: invalid label byte");
    name.push_back(static_cast<char>(ch));
  }
  if (name.empty())
    return fail(error, "RealLive save: empty label");
  out->name = name;
  out->payloadOffset = 0x38;
  out->payloadBytes = out->sectionBytes > out->payloadOffset
                          ? std::min<std::size_t>(out->sectionBytes -
                                                      out->payloadOffset,
                                                  bytes.size() -
                                                      out->payloadOffset)
                          : 0;
  return true;
}

bool projectAvgSaveState(const std::vector<std::uint8_t> &bytes,
                         AvgSaveState *out, std::string *error) {
  if (!out)
    return fail(error, "RealLive save: missing state output");
  if (!parseAvgSaveHeader(bytes, &out->header, error))
    return false;
  out->words.clear();
  out->strings.clear();

  const auto end = std::min<std::size_t>(bytes.size(),
                                         out->header.payloadOffset +
                                             out->header.payloadBytes);
  for (std::size_t p = out->header.payloadOffset; p + 4 <= end; p += 4)
    out->words.push_back(u32(bytes, p));

  std::string current;
  std::size_t start = 0;
  for (std::size_t p = out->header.payloadOffset; p < end; ++p) {
    const auto ch = bytes[p];
    if (ch >= 0x20 && ch <= 0x7e) {
      if (current.empty())
        start = p;
      current.push_back(static_cast<char>(ch));
      continue;
    }
    if (current.size() >= 4)
      out->strings.push_back({start, current});
    current.clear();
  }
  if (current.size() >= 4)
    out->strings.push_back({start, current});
  return true;
}

bool projectAvgSaveSemantics(const std::vector<std::uint8_t> &bytes,
                             AvgSaveSemantics *out, std::string *error) {
  if (!out)
    return fail(error, "RealLive save: missing semantics output");
  AvgSaveState state;
  if (!projectAvgSaveState(bytes, &state, error))
    return false;
  out->populatedWords.clear();
  out->fontName.clear();
  for (std::size_t i = 0; i < state.words.size(); ++i)
    if (state.words[i])
      out->populatedWords.emplace_back(
          state.header.payloadOffset + i * 4, state.words[i]);
  for (const auto &entry : state.strings)
    if (entry.text.find("Font") != std::string::npos ||
        entry.text.find("Sans") != std::string::npos)
      out->fontName = entry.text;
  return true;
}

} // namespace RealLive
