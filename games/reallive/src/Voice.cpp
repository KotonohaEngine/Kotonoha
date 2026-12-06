#include <Kotonoha/Filesystem/Adapters/StreamAdapter.hpp>
#include <Kotonoha/core/AssetProvider.hpp>
#include <RealLive/Voice.hpp>
#include <RealLive/VoiceCodec.hpp>
#include <algorithm>
#include <cctype>
#include <limits>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace RealLive {
namespace {
std::string lower(std::string s) {
  for (auto &c : s)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
std::uint32_t read32(const std::vector<std::uint8_t> &b, std::size_t p) {
  return b.at(p) | (std::uint32_t(b.at(p + 1)) << 8) |
         (std::uint32_t(b.at(p + 2)) << 16) |
         (std::uint32_t(b.at(p + 3)) << 24);
}
} // namespace
VoiceIndex::VoiceIndex(const std::filesystem::path &root) {
  auto dir = root / "KOE";
  if (!std::filesystem::is_directory(dir))
    dir = root / "koe";
  if (!std::filesystem::is_directory(dir))
    return;
  const std::regex pattern("z?0*([0-9]{6,9})\\.(ogg|wav|nwa|koe)",
                           std::regex::icase);
  const std::regex nwkPattern("z?0*([0-9]{1,4})\\.(nwk|nwa|ovk)",
                              std::regex::icase);
  for (const auto &entry : std::filesystem::recursive_directory_iterator(dir)) {
    if (!entry.is_regular_file())
      continue;
    std::smatch match;
    const auto name = lower(entry.path().filename().string());
    if (std::regex_match(name, match, pattern)) {
      files_.emplace(
          std::stoi(match[1].str()),
          Entry{"", entry.path(), 0, std::filesystem::file_size(entry.path())});
    } else if (std::regex_match(name, match, nwkPattern)) {
      const int archive = std::stoi(match[1].str());
      const auto ext = lower(entry.path().extension().string());
      const std::size_t stride = (ext == ".ovk") ? 16 : 12;
      Kotonoha::Filesystem::InputFile input(entry.path(), std::ios::binary);
      std::uint8_t countBytes[4]{};
      if (!input.read(reinterpret_cast<char *>(countBytes), 4))
        continue;
      const auto count = std::uint32_t(countBytes[0]) |
                         (std::uint32_t(countBytes[1]) << 8) |
                         (std::uint32_t(countBytes[2]) << 16) |
                         (std::uint32_t(countBytes[3]) << 24);
      if (count > 1000000)
        continue;
      std::vector<std::uint8_t> table(4 + std::size_t(count) * stride);
      std::copy(countBytes, countBytes + 4, table.begin());
      if (!input.read(reinterpret_cast<char *>(table.data() + 4),
                      std::streamsize(table.size() - 4)))
        continue;
      auto payloadLocal = entry.path();
      if (ext == ".nwk") {
        auto nwaLower = entry.path();
        nwaLower.replace_extension(".nwa");
        auto nwaUpper = entry.path();
        nwaUpper.replace_extension(".NWA");
        if (std::filesystem::is_regular_file(nwaLower))
          payloadLocal = nwaLower;
        else if (std::filesystem::is_regular_file(nwaUpper))
          payloadLocal = nwaUpper;
      }
      for (const auto &slice : parseVoiceSlices(table, stride))
        files_[archive * 100000 + int(slice.number)] =
            Entry{"", payloadLocal, slice.offset, slice.size};
    }
  }
}
VoiceIndex::VoiceIndex(const std::vector<std::string> &assets) {
  const std::regex pattern("z?0*([0-9]{6,9})\\.(ogg|wav|nwa|koe)",
                           std::regex::icase);
  for (const auto &id : assets) {
    std::smatch match;
    const auto name = lower(std::filesystem::path(id).filename().string());
    if (std::regex_match(name, match, pattern))
      files_.emplace(std::stoi(match[1].str()),
                     Entry{"", std::filesystem::u8path(id), 0, 0});
  }
}
VoiceIndex::VoiceIndex(const std::vector<std::string> &assets, Reader reader,
                       LocalPath localPath, StreamOpener openStream)
    : reader_(std::move(reader)), openStream_(std::move(openStream)) {
  const std::regex pattern("z?0*([0-9]{6,9})\\.(ogg|wav|nwa|koe)",
                           std::regex::icase);
  for (const auto &id : assets) {
    std::smatch match;
    const auto name = lower(std::filesystem::path(id).filename().string());
    if (std::regex_match(name, match, pattern))
      files_.emplace(std::stoi(match[1].str()),
                     Entry{id, std::filesystem::u8path(localPath(id)), 0, 0});
  }
  const std::regex nwkPattern("z?0*([0-9]{1,4})\\.(nwk|nwa|ovk)",
                              std::regex::icase);
  for (const auto &asset : assets) {
    std::smatch match;
    const auto name = lower(std::filesystem::path(asset).filename().string());
    if (!std::regex_match(name, match, nwkPattern))
      continue;
    const int archive = std::stoi(match[1].str());
    const auto ext = lower(std::filesystem::path(asset).extension().string());
    const std::size_t stride = (ext == ".ovk") ? 16 : 12;
    const auto local = std::filesystem::u8path(localPath(asset));

    // Determine the corresponding audio payload asset (e.g. .NWA instead of
    // .NWK)
    std::string payloadAsset = asset;
    std::filesystem::path payloadLocal = local;
    auto extPos = asset.rfind('.');
    if (extPos != std::string::npos && ext != ".ovk") {
      std::string nwaCandidate = asset.substr(0, extPos) + ".nwa";
      std::string nwaUpperCandidate = asset.substr(0, extPos) + ".NWA";
      auto foundIt =
          std::find_if(assets.begin(), assets.end(), [&](const std::string &a) {
            return lower(a) == lower(nwaCandidate) ||
                   lower(a) == lower(nwaUpperCandidate);
          });
      if (foundIt != assets.end()) {
        payloadAsset = *foundIt;
        payloadLocal = std::filesystem::u8path(localPath(payloadAsset));
      }
    }

    std::vector<std::uint8_t> table;
    if (!local.empty()) {
      Kotonoha::Filesystem::InputFile input(local, std::ios::binary);
      std::uint8_t countBytes[4]{};
      if (!input.read(reinterpret_cast<char *>(countBytes), 4))
        continue;
      const auto count = std::uint32_t(countBytes[0]) |
                         (std::uint32_t(countBytes[1]) << 8) |
                         (std::uint32_t(countBytes[2]) << 16) |
                         (std::uint32_t(countBytes[3]) << 24);
      if (count > 1000000)
        continue;
      table.resize(4 + std::size_t(count) * stride);
      std::copy(countBytes, countBytes + 4, table.begin());
      if (!input.read(reinterpret_cast<char *>(table.data() + 4),
                      std::streamsize(table.size() - 4)))
        continue;
    } else if (openStream_) {
      if (auto stream = openStream_(asset)) {
        std::uint8_t countBytes[4]{};
        if (stream->read(countBytes, 4) != 4)
          continue;
        const auto count = std::uint32_t(countBytes[0]) |
                           (std::uint32_t(countBytes[1]) << 8) |
                           (std::uint32_t(countBytes[2]) << 16) |
                           (std::uint32_t(countBytes[3]) << 24);
        if (count > 1000000)
          continue;
        const std::size_t tableBytes = std::size_t(count) * stride;
        table.resize(4 + tableBytes);
        std::copy(countBytes, countBytes + 4, table.begin());
        std::size_t got = 0;
        while (got < tableBytes) {
          const std::size_t n =
              stream->read(table.data() + 4 + got, tableBytes - got);
          if (n == 0)
            break;
          got += n;
        }
        if (got != tableBytes)
          continue;
      } else if (reader_) {
        table = reader_(asset);
      }
    } else if (reader_) {
      table = reader_(asset);
    }
    for (const auto &slice : parseVoiceSlices(table, stride))
      files_[archive * 100000 + int(slice.number)] =
          Entry{payloadAsset, payloadLocal, slice.offset, slice.size};
  }
}
std::optional<std::vector<std::uint8_t>> VoiceIndex::read(int id) const {
  auto it = files_.find(id);
  if (it == files_.end())
    return std::nullopt;
  const auto &entry = it->second;
  const auto payload =
      [&](std::uint64_t total) -> std::optional<std::uint64_t> {
    if (entry.offset > total)
      return std::nullopt;
    const auto size = entry.size ? entry.size : total - entry.offset;
    if (size > total - entry.offset)
      return std::nullopt;
    return size;
  };
  if (!entry.local.empty()) {
    Kotonoha::Filesystem::InputFile input(entry.local, std::ios::binary);
    if (!input.seekg(std::streamoff(entry.offset)))
      return std::nullopt;
    const auto size = payload(std::filesystem::file_size(entry.local));
    if (!size)
      return std::nullopt;
    std::vector<std::uint8_t> bytes(static_cast<size_t>(*size));
    if (!input.read(reinterpret_cast<char *>(bytes.data()),
                    std::streamsize(bytes.size())))
      return std::nullopt;
    return bytes;
  }
  if (entry.asset.empty())
    return std::nullopt;
  if (openStream_) {
    if (auto stream = openStream_(entry.asset)) {
      const auto size = payload(stream->size());
      if (!size)
        return std::nullopt;
      if (!stream->seek(entry.offset))
        return std::nullopt;
      std::vector<std::uint8_t> bytes(static_cast<size_t>(*size));
      std::size_t got = 0;
      while (got < bytes.size()) {
        const std::size_t n =
            stream->read(bytes.data() + got, bytes.size() - got);
        if (n == 0)
          return std::nullopt;
        got += n;
      }
      return bytes;
    }
  }
  if (!reader_)
    return std::nullopt;
  auto bytes = reader_(entry.asset);
  const auto size = payload(bytes.size());
  if (!size)
    return std::nullopt;
  const auto begin = static_cast<std::ptrdiff_t>(entry.offset);
  return std::vector<std::uint8_t>(
      bytes.begin() + begin,
      bytes.begin() + begin + static_cast<std::ptrdiff_t>(*size));
}
std::optional<std::filesystem::path> VoiceIndex::find(int id) const {
  auto it = files_.find(id);
  if (it == files_.end() || it->second.local.empty())
    return std::nullopt;
  return it->second.local;
}
AudioConfig parseAudioConfig(std::string_view ini) {
  AudioConfig out;
  const std::regex track(
      R"rx(^\s*#DSTRACK\s*=\s*([0-9]+)\s*-\s*([0-9]+)\s*-\s*([0-9]+)\s*=\s*"([^"]*)"\s*=\s*"([^"]*)")rx",
      std::regex::icase);
  const std::regex effect(
      R"rx(^\s*#SE\.([0-9]+)\s*=\s*"([^"]*)"\s*[,=]\s*([0-9]+))rx",
      std::regex::icase);
  std::istringstream stream{std::string(ini)};
  std::string line;
  while (std::getline(stream, line)) {
    std::smatch m;
    if (std::regex_search(line, m, track)) {
      AudioTrack t{lower(m[5].str()), m[4].str(), std::stoll(m[1].str()),
                   std::stoll(m[2].str()), std::stoll(m[3].str())};
      out.tracks[t.name] = std::move(t);
    } else if (std::regex_search(line, m, effect))
      out.soundEffects[std::stoi(m[1].str())] = {m[2].str(),
                                                 std::stoi(m[3].str())};
  }
  return out;
}
} // namespace RealLive
