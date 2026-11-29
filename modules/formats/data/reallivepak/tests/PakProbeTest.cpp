#include <RealLive/PakProbe.hpp>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void check(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}

std::vector<std::uint8_t> head(std::ifstream &file) {
  std::vector<std::uint8_t> bytes(0x1000);
  file.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
  bytes.resize(static_cast<std::size_t>(file.gcount()));
  return bytes;
}

void synthetic() {
  std::vector<std::uint8_t> bytes(64, 0);
  const std::uint32_t fields[] = {0x20, 2, 100001, 4};
  for (std::size_t i = 0; i < 4; ++i)
    for (std::int32_t b = 0; b < 4; ++b)
      bytes[4 * i + b] = static_cast<std::uint8_t>(fields[i] >> (8 * b));
  bytes[0x20] = 1;
  bytes[0x21] = 6;
  bytes[0x22] = 0x0B;
  bytes[0x23] = 8;
  const auto header = RealLive::parsePakHeader(bytes);
  check(header.has_value(), "synthetic PAK header must be accepted");
  check(header->dataOffset == 0x20 && header->entryCount == 2 &&
            header->baseId == 100001 && header->flags == 4,
        "synthetic PAK fields must round-trip");
  // Numeric-id archives use the same marker slot with a different version.
  bytes[0x20] = 2;
  bytes[0x21] = 6;
  bytes[0x22] = 3;
  bytes[0x23] = 1;
  check(RealLive::parsePakHeader(bytes).has_value(),
        "numeric-id PAK marker must be accepted");
  bytes[0x20] = 0; // unknown marker
  check(!RealLive::parsePakHeader(bytes), "unknown marker must be rejected");
  bytes.resize(20);
  check(!RealLive::parsePakHeader(bytes), "truncated header must be rejected");
}

void localSample(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    std::cerr << "[SKIP] PAK sample not available: " << path << "\n";
    return;
  }
  const auto bytes = head(file);
  file.seekg(0, std::ios::end);
  const auto size = static_cast<std::uint64_t>(file.tellg());
  const auto header = RealLive::parsePakHeader(bytes, size);
  if (!header) {
    std::cerr << "raw:";
    for (auto b : bytes)
      std::cerr << " " << std::hex << unsigned(b);
    std::cerr << std::dec << " size=" << size << "\n";
  }
  check(header.has_value(), "retail PAK header must be accepted");
  check(header->dataOffset >= 32 && header->entryCount > 0,
        "retail PAK header must describe a data section and entries");
  std::cout << "PAK " << path << " dataOffset=0x" << std::hex
            << header->dataOffset << " count=" << std::dec
            << header->entryCount << " baseId=" << header->baseId << "\n";
  // The header count is not the named-record count; scan the full table.
  const auto entries = RealLive::findPakEntries(bytes, size);
  check(!entries.empty(), "retail PAK entry table must be found");
  std::cout << "  entries=" << entries.size() << " first offset=0x" << std::hex
            << entries.front().offset << " size=" << std::dec
            << entries.front().size << "\n";
  if (path.find("SCRIPT.PAK") != std::string::npos && entries.size() > 1) {
    std::ifstream all(path, std::ios::binary);
    const std::vector<std::uint8_t> full(
        (std::istreambuf_iterator<char>(all)),
        std::istreambuf_iterator<char>());
    const auto payload = RealLive::extractPakEntry(full, entries[1]);
    check(payload.size() == entries[1].size,
          "PAK payload must be copied at the declared offset and size");
    const auto found = std::search(payload.begin(), payload.end(),
                                   "s happened?", "s happened?" + 11);
    check(found != payload.end(),
          "retail SCRIPT.PAK payload must contain its original scene text");
    std::cout << "  extracted payload=" << payload.size() << " bytes\n";
  }
  const auto names = RealLive::parsePakNamedDirectory(
      bytes, header->dataOffset + 0x20, 1024);
  if (!names.empty()) {
    check(names.front().resourceId == 1 && !names.front().name.empty(),
          "first named PAK entry must have resource id 1 and a name");
    std::cout << "  named entries=" << names.size() << " first="
              << names.front().name << " last=" << names.back().name << "\n";
  }
}

} // namespace

int main(int argc, char **argv) {
  try {
    synthetic();
    if (argc > 1)
      localSample(argv[1]);
    else if (const char *path = std::getenv("REALLIVE_PAK_SAMPLE"))
      localSample(path);
    else
      std::cerr << "[SKIP] set REALLIVE_PAK_SAMPLE to a local AIR .PAK file\n";
    std::cout << "RealLive PAK probe tests PASS\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "RealLive PAK probe tests FAIL: " << error.what() << "\n";
    return 1;
  }
}
