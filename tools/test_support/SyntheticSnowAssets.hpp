#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <stdexcept>
#include <vector>

namespace KotonohaTest {

inline void writeU32(std::ostream &out, std::uint32_t value) {
  for (int shift = 0; shift < 32; shift += 8)
    out.put(static_cast<char>(value >> shift));
}

// SnowAssets indexes an 80-byte DAT directory record. A zero-length payload
// is sufficient for input tests, which never decode a retail image.
inline void writeMinimalSnowAssets(const std::filesystem::path &directory) {
  std::filesystem::create_directories(directory);
  {
    std::ofstream script(directory / "SCRIPT.DAT", std::ios::binary);
    script.write("\0", 1);
    if (!script)
      throw std::runtime_error("cannot create synthetic SCRIPT.DAT");
  }

  std::array<std::uint8_t, 80> record{};
  constexpr char name[] = "synthetic.evd";
  std::copy(name, name + sizeof(name) - 1, record.begin() + 4);
  std::vector<std::uint8_t> packed;
  for (std::size_t offset = 0; offset < record.size(); offset += 8) {
    packed.push_back(0);
    const auto count = std::min<std::size_t>(8, record.size() - offset);
    packed.insert(packed.end(), record.begin() + offset,
                  record.begin() + offset + count);
  }
  std::ofstream graphic(directory / "GRAPHIC.DAT", std::ios::binary);
  graphic.write(reinterpret_cast<const char *>(packed.data()), packed.size());
  writeU32(graphic, static_cast<std::uint32_t>(packed.size()) ^ 0xf0f0f0f0u);
  writeU32(graphic, static_cast<std::uint32_t>(record.size()) ^ 0xf0f0f0f0u);
  writeU32(graphic, 0);
  if (!graphic)
    throw std::runtime_error("cannot create synthetic GRAPHIC.DAT");
}

} // namespace KotonohaTest
