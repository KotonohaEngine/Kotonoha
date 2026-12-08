// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <Kotonoha/core/AssetProvider.hpp>
#include <NitroPak/PakArchive.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace NitroPak {

// Read-only asset adapter mounting every version-3 .pak in a NitroSystem game
// folder. Headers/TOCs stay resident; entry payload ranges are read on demand.
class NitroPakAssets final : public Kotonoha::AssetProvider {
public:
  struct AssetRange {
    std::string archivePath;
    std::uint64_t offset = 0;
    std::uint64_t length = 0;
  };

  explicit NitroPakAssets(const std::string &directory);

  std::string name() const override { return "NitroSystem PAK archives"; }
  bool containsAsset(const std::string &path) const override;
  std::vector<Uint8> readAsset(const std::string &path) const override;
  std::vector<std::string> listAsset(const std::string &prefix) const override;
  std::optional<AssetRange>
  rangeForAsset(const std::string &path) const;

private:
  struct MountedArchive {
    std::string path;
    std::shared_ptr<PakArchive> archive;
  };
  std::vector<MountedArchive> archives_;
};

} // namespace NitroPak
