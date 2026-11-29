// Synthetic MPEG-PS headers plus optional local .ngs validation.
#include <MpegPs/Container.hpp>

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

std::vector<std::uint8_t> build() {
  // Minimal MPEG-2 pack header followed by a system header with one video
  // (0xE0) and one audio (0xC0) elementary stream.
  std::vector<std::uint8_t> bytes = {
      0x00, 0x00, 0x01, 0xBA, 0x21, 0x00, 0x01, 0x00,
      0x03, 0x80, 0x6F, 0x8F, 0x00, 0x00,
      0x00, 0x00, 0x01, 0xBB, 0x00, 0x10,
      0x80, 0x00, 0x00, 0x04,
      0xE0, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00,
      0xC0, 0x00, 0x02, 0x00, 0x00};
  return bytes;
}

} // namespace

int main() {
  try {
    MpegPs::ContainerInfo info;
    std::string error;
    const auto bytes = build();
    require(MpegPs::isProgramStream(bytes), "MPEG-PS start code must match");
    require(MpegPs::parseHeader(bytes, &info, &error),
            "synthetic MPEG-PS header must parse: " + error);
    require(info.hasSystemHeader && info.streams.size() == 2,
            "system header must list two streams");
    require(info.streams[0].video && !info.streams[0].audio &&
                info.streams[1].audio && !info.streams[1].video,
            "MPEG-PS stream kinds must be classified");

    auto bad = bytes;
    bad[3] = 0;
    require(!MpegPs::parseHeader(bad, &info, &error),
            "non MPEG-PS input must be rejected");

    if (const char *path = std::getenv("NGS_SAMPLE")) {
      std::ifstream file(path, std::ios::binary);
      if (file) {
        const std::vector<std::uint8_t> local(
            (std::istreambuf_iterator<char>(file)),
            std::istreambuf_iterator<char>());
        MpegPs::ContainerInfo localInfo;
        require(MpegPs::parseHeader(local, &localInfo, &error),
                "local .ngs must parse: " + error);
        std::cout << "local .ngs streams=" << localInfo.streams.size()
                  << " muxRate=" << localInfo.muxRate << "\n";
      }
    }

    std::cout << "MPEG-PS container regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "MPEG-PS container regression: " << failure.what() << '\n';
    return 1;
  }
}
