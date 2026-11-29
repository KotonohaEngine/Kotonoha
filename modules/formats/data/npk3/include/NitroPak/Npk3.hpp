#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace NitroPak {

// Header of the NPK3 v1 containers used by later Nitro+ titles (e.g. Full
// Metal Daemon Muramasa). Only fields that can be validated from local samples
// are exposed; encrypted file-table records are not guessed here.
struct Npk3Header {
  std::uint32_t version = 0;
  std::array<std::uint8_t, 16> key{};
  std::uint32_t entryCount = 0;
  std::uint32_t tableSize = 0;
  std::size_t tableOffset = 0;
  std::size_t dataOffset = 0;
};

bool parseNpk3Header(const std::vector<std::uint8_t> &bytes,
                     Npk3Header *out, std::string *error);

} // namespace NitroPak
