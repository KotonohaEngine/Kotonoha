// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <Kotonoha/core/AssetProvider.hpp>
#include <NitroPak/PakArchive.hpp>

#include <memory>
#include <string>
#include <vector>

namespace NitroPak {

// Read-only asset adapter mounting every version-3 .pak in a NitroSystem game
// folder. The current parser owns archive bytes in memory and decodes entries on demand.
class NitroPakAssets final : public Kotonoha::AssetProvider {
public:
  explicit NitroPakAssets(const std::string &directory);

  std::string name() const override { return "NitroSystem PAK archives"; }
  bool containsAsset(const std::string &path) const override;
  std::vector<Uint8> readAsset(const std::string &path) const override;
  std::vector<std::string> listAsset(const std::string &prefix) const override;

private:
  std::vector<std::shared_ptr<PakArchive>> archives_;
};

} // namespace NitroPak
