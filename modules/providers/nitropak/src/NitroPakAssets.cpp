#include <NitroPak/NitroPakAssets.hpp>
#include <Kotonoha/Filesystem/Filesystem.hpp>
#include <Kotonoha/Filesystem/GameSourceProbe.hpp>

#include <algorithm>
#include <cctype>
#include <limits>
#include <stdexcept>

namespace NitroPak {
namespace {

std::string normalize(std::string path) {
  std::replace(path.begin(), path.end(), '\\', '/');
  std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  while (!path.empty() && path.front() == '/')
    path.erase(path.begin());
  return path;
}

} // namespace

NitroPakAssets::NitroPakAssets(const std::string &directory) {
  auto source = Kotonoha::Filesystem::Filesystem::mount(directory);
  for (const auto &entry :
       Kotonoha::Filesystem::listGameSourceFiles(*source)) {
    if (entry.type != Kotonoha::Filesystem::FileType::Regular)
      continue;
    const auto extension = entry.path.find_last_of('.');
    if (extension == std::string::npos)
      continue;
    std::string suffix = entry.path.substr(extension);
    std::transform(suffix.begin(), suffix.end(), suffix.begin(),
                   [](unsigned char c) {
                     return static_cast<char>(std::tolower(c));
                   });
    if (suffix != ".pak")
      continue;
    try {
      auto file = source->open(entry.path);
      const auto archiveSize = file->size();
      if (archiveSize < static_cast<std::int64_t>(PakArchive::kHeaderSize))
        continue;
      std::vector<std::uint8_t> prefix(PakArchive::kHeaderSize);
      const auto headerBytes = file->readBounded(prefix.data(), prefix.size());
      if (headerBytes != static_cast<std::int64_t>(prefix.size()))
        continue;
      const auto tocSize = static_cast<std::uint64_t>(
          prefix[272] | (std::uint32_t(prefix[273]) << 8) |
          (std::uint32_t(prefix[274]) << 16) |
          (std::uint32_t(prefix[275]) << 24));
      if (tocSize == 0 ||
          tocSize > static_cast<std::uint64_t>(archiveSize) - prefix.size())
        continue;
      const auto oldSize = prefix.size();
      prefix.resize(oldSize + static_cast<std::size_t>(tocSize));
      std::size_t cursor = oldSize;
      while (cursor < prefix.size()) {
        const auto got = file->readBounded(prefix.data() + cursor,
                                           prefix.size() - cursor);
        if (got <= 0)
          break;
        cursor += static_cast<std::size_t>(got);
      }
      if (cursor != prefix.size())
        continue;
      const std::string archivePath = entry.path;
      auto reader = [source, archivePath](std::uint64_t offset,
                                          std::size_t count) {
        auto range = source->open(archivePath);
        if (offset > static_cast<std::uint64_t>(
                         std::numeric_limits<std::int64_t>::max()) ||
            range->seek(static_cast<std::int64_t>(offset),
                        Kotonoha::Filesystem::SeekOrigin::Begin) < 0)
          throw std::runtime_error("NitroPak: cannot seek archive range");
        std::vector<std::uint8_t> bytes(count);
        std::size_t read = 0;
        while (read < count) {
          const auto got =
              range->readBounded(bytes.data() + read, count - read);
          if (got <= 0)
            break;
          read += static_cast<std::size_t>(got);
        }
        bytes.resize(read);
        return bytes;
      };
      archives_.push_back(
          {archivePath,
           std::make_shared<PakArchive>(std::move(prefix),
                                        static_cast<std::uint64_t>(archiveSize),
                                        std::move(reader))});
    } catch (const std::exception &) {
      // Skip unreadable/non-version-3 PAK files; other archives may still work.
      continue;
    }
  }
  if (archives_.empty())
    throw std::runtime_error("NitroSystem: no readable .pak archives in " +
                             directory);
}

bool NitroPakAssets::containsAsset(const std::string &path) const {
  const auto key = normalize(path);
  for (const auto &archive : archives_)
    if (archive.archive->contains(key))
      return true;
  return false;
}

std::vector<Uint8> NitroPakAssets::readAsset(const std::string &path) const {
  const auto key = normalize(path);
  for (const auto &archive : archives_)
    if (archive.archive->contains(key))
      return archive.archive->read(key);
  throw std::runtime_error("NitroSystem PAK: asset not found: " + path);
}

std::vector<std::string>
NitroPakAssets::listAsset(const std::string &prefix) const {
  const auto key = normalize(prefix);
  std::vector<std::string> result;
  for (const auto &archive : archives_) {
    for (const auto &name : archive.archive->names()) {
      if (name.rfind(key, 0) == 0)
        result.push_back(name);
    }
  }
  std::sort(result.begin(), result.end());
  result.erase(std::unique(result.begin(), result.end()), result.end());
  return result;
}

std::optional<NitroPakAssets::AssetRange>
NitroPakAssets::rangeForAsset(const std::string &path) const {
  const auto key = normalize(path);
  for (const auto &archive : archives_) {
    const auto range = archive.archive->storedRange(key);
    if (range)
      return AssetRange{archive.path, range->first, range->second};
  }
  return std::nullopt;
}

} // namespace NitroPak
