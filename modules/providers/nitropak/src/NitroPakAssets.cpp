#include <NitroPak/NitroPakAssets.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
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
  std::error_code error;
  for (const auto &entry :
       std::filesystem::directory_iterator(directory, error)) {
    if (error)
      break;
    if (!entry.is_regular_file() ||
        entry.path().extension().string() != ".pak")
      continue;
    try {
      archives_.push_back(std::make_shared<PakArchive>(
          PakArchive::openFile(entry.path())));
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
    if (archive->contains(key))
      return true;
  return false;
}

std::vector<Uint8> NitroPakAssets::readAsset(const std::string &path) const {
  const auto key = normalize(path);
  for (const auto &archive : archives_)
    if (archive->contains(key))
      return archive->read(key);
  throw std::runtime_error("NitroSystem PAK: asset not found: " + path);
}

std::vector<std::string>
NitroPakAssets::listAsset(const std::string &prefix) const {
  const auto key = normalize(prefix);
  std::vector<std::string> result;
  for (const auto &archive : archives_) {
    for (const auto &name : archive->names()) {
      if (name.rfind(key, 0) == 0)
        result.push_back(name);
    }
  }
  std::sort(result.begin(), result.end());
  result.erase(std::unique(result.begin(), result.end()), result.end());
  return result;
}

} // namespace NitroPak
