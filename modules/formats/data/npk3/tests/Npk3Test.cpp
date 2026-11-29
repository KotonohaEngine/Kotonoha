// Synthetic NPK3 header plus optional local Muramasa archives.
#include <NitroPak/Npk3.hpp>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool value, const std::string &message) {
  if (!value)
    throw std::runtime_error(message);
}

std::vector<std::uint8_t> build() {
  std::vector<std::uint8_t> bytes(64, 0);
  const char magic[] = "NPK3";
  for (std::size_t i = 0; i < 4; ++i)
    bytes[i] = static_cast<std::uint8_t>(magic[i]);
  bytes[4] = 1;
  for (std::size_t i = 0; i < 16; ++i)
    bytes[8 + i] = static_cast<std::uint8_t>(0xa0 + i);
  bytes[24] = 2;
  bytes[28] = 32;
  return bytes;
}

} // namespace

int main() {
  try {
    NitroPak::Npk3Header header;
    std::string error;
    require(NitroPak::parseNpk3Header(build(), &header, &error),
            "synthetic NPK3 header must parse: " + error);
    require(header.version == 1 && header.entryCount == 2 &&
                header.tableSize == 32 && header.tableOffset == 32 &&
                header.dataOffset == 64 && header.key[0] == 0xa0 &&
                header.key[15] == 0xaf,
            "synthetic NPK3 fields must round-trip");

    auto bad = build();
    bad[0] = 0;
    require(!NitroPak::parseNpk3Header(bad, &header, &error),
            "bad magic must be rejected");
    bad = build();
    bad[28] = 0xff;
    require(!NitroPak::parseNpk3Header(bad, &header, &error),
            "out-of-range table must be rejected");
    require(!NitroPak::parseNpk3Header(std::vector<std::uint8_t>(16, 0),
                                       &header, &error),
            "truncated header must be rejected");

    if (const char *path = std::getenv("NPK3_SAMPLE")) {
      std::ifstream file(path, std::ios::binary);
      require(file.good(), "NPK3_SAMPLE must be readable");
      const std::vector<std::uint8_t> bytes(
          (std::istreambuf_iterator<char>(file)),
          std::istreambuf_iterator<char>());
      NitroPak::Npk3Header local;
      require(NitroPak::parseNpk3Header(bytes, &local, &error),
              "local NPK3 must parse: " + error);
      std::cout << "local NPK3 entries=" << local.entryCount
                << " table=" << local.tableSize << "\n";
    }

    if (const char *dirPath = std::getenv("NPK3_DIR")) {
      std::size_t archives = 0, entries = 0;
      for (const auto &file :
           std::filesystem::directory_iterator(dirPath)) {
        if (file.path().extension() != ".npk")
          continue;
        std::ifstream input(file.path(), std::ios::binary);
        if (!input)
          continue;
        const std::vector<std::uint8_t> bytes(
            (std::istreambuf_iterator<char>(input)),
            std::istreambuf_iterator<char>());
        NitroPak::Npk3Header header;
        require(NitroPak::parseNpk3Header(bytes, &header, &error),
                "local NPK3 header must parse: " + file.path().string() +
                    " " + error);
        ++archives;
        entries += header.entryCount;
      }
      std::cout << "local NPK3 archives=" << archives
                << " entries=" << entries << "\n";
    }

    std::cout << "NPK3 header regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "NPK3 header regression: " << failure.what() << '\n';
    return 1;
  }
}
