// Synthetic BOWG/BOWX round trip plus an optional local retail sample.
#include <Artemis/SaveCodec.hpp>

#include <zlib.h>

#include <cstdint>
#include <cstdlib>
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

std::vector<std::uint8_t> build(const char *magic, const std::string &value) {
  uLongf length = compressBound(value.size());
  std::vector<std::uint8_t> compressed(length);
  require(compress(compressed.data(), &length,
                   reinterpret_cast<const Bytef *>(value.data()),
                   value.size()) == Z_OK,
          "synthetic zlib compression must succeed");
  compressed.resize(length);
  std::vector<std::uint8_t> out(12);
  for (std::size_t i = 0; i < 4; ++i)
    out[i] = static_cast<std::uint8_t>(magic[i]);
  const std::uint32_t fields[] = {0x3ebu,
                                  static_cast<std::uint32_t>(value.size())};
  for (std::size_t i = 0; i < 2; ++i)
    for (std::size_t b = 0; b < 4; ++b)
      out[4 + 4 * i + b] = static_cast<std::uint8_t>(fields[i] >> (8 * b));
  out.insert(out.end(), compressed.begin(), compressed.end());
  return out;
}

void localSample(const char *path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    std::cerr << "[SKIP] Artemis save not available: " << path << "\n";
    return;
  }
  const std::vector<std::uint8_t> bytes(
      (std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  Artemis::ArtemisSave save;
  std::string error;
  require(Artemis::parseArtemisSave(bytes, &save, &error),
          "local Artemis save must decode: " + error);
  require(save.payload.size() == save.decodedSize,
          "decoded payload size must match the header");
  std::cout << "local " << save.magic << " version=" << std::hex
            << save.version << std::dec << " decoded=" << save.payload.size()
            << " bytes\n";
}

} // namespace

int main() {
  try {
    const std::string value = "ARTEMIS_SAVE_V1 synthetic payload";
    Artemis::ArtemisSave save;
    std::string error;
    require(Artemis::parseArtemisSave(build("BOWG", value), &save, &error),
            "synthetic BOWG must decode: " + error);
    require(save.magic == "BOWG" && save.version == 0x3eb &&
                std::string(save.payload.begin(), save.payload.end()) == value,
            "synthetic BOWG fields must round-trip");
    require(Artemis::parseArtemisSave(build("BOWX", value), &save, &error) &&
                save.magic == "BOWX",
            "synthetic BOWX must decode");

    auto corrupt = build("BOWG", value);
    corrupt[12] ^= 0xff;
    require(!Artemis::parseArtemisSave(corrupt, &save, &error),
            "corrupt zlib stream must be rejected");
    require(!Artemis::parseArtemisSave(std::vector<std::uint8_t>(8, 0), &save,
                                       &error),
            "truncated header must be rejected");

    if (const char *path = std::getenv("ARTEMIS_SAVE_SAMPLE"))
      localSample(path);
    else
      std::cerr << "[SKIP] set ARTEMIS_SAVE_SAMPLE to a local BOWG/BOWX file\n";
    std::cout << "Artemis save codec regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "Artemis save codec regression: " << failure.what() << '\n';
    return 1;
  }
}
