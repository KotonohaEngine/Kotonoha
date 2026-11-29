// Synthetic AVG_* header vectors plus optional local retail samples.
#include <RealLive/SaveCodec.hpp>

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

std::vector<std::uint8_t> build(const char *name) {
  std::vector<std::uint8_t> bytes(0x80, 0);
  const std::uint32_t section = 0x80;
  for (std::size_t b = 0; b < 4; ++b)
    bytes[b] = static_cast<std::uint8_t>(section >> (8 * b));
  const std::uint32_t marker = 0x2712;
  for (std::size_t b = 0; b < 4; ++b)
    bytes[4 + b] = static_cast<std::uint8_t>(marker >> (8 * b));
  bytes[8] = 0xe9;
  bytes[9] = 0x07;
  for (std::size_t i = 0; i < std::string(name).size(); ++i)
    bytes[0x18 + i] = static_cast<std::uint8_t>(name[i]);
  return bytes;
}

void localSample(const char *path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    std::cerr << "[SKIP] RealLive save not available: " << path << "\n";
    return;
  }
  const std::vector<std::uint8_t> bytes(
      (std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  RealLive::AvgSaveHeader header;
  std::string error;
  require(RealLive::parseAvgSaveHeader(bytes, &header, &error),
          "local RealLive save header must parse: " + error);
  std::cout << "local save " << header.name << " v" << header.version << " bytes="
            << header.sectionBytes << "\n";
}

} // namespace

int main() {
  try {
    RealLive::AvgSaveHeader header;
    std::string error;
    require(RealLive::parseAvgSaveHeader(build("AVG_GLOBAL_SAVE"), &header,
                                         &error),
            "synthetic header must parse: " + error);
    require(header.marker == 0x2712 && header.version == 2025 &&
                header.name == "AVG_GLOBAL_SAVE" && header.payloadBytes == 0x48,
            "synthetic AVG_* fields must round-trip");
    auto bad = build("AVG_GLOBAL_SAVE");
    bad[4] = 0;
    require(!RealLive::parseAvgSaveHeader(bad, &header, &error),
            "wrong marker must be rejected");
    require(!RealLive::parseAvgSaveHeader(std::vector<std::uint8_t>(8, 0),
                                          &header, &error),
            "truncated header must be rejected");

    if (const char *path = std::getenv("REALLIVE_SAVE_SAMPLE"))
      localSample(path);
    else
      std::cerr << "[SKIP] set REALLIVE_SAVE_SAMPLE to a local .sav file\n";
    std::cout << "RealLive save header regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "RealLive save header regression: " << failure.what() << '\n';
    return 1;
  }
}
