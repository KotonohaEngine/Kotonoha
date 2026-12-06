#pragma once
// Shared by the provider and native atlas layout consumers.

#include <cstdint>
#include <vector>

namespace LucaSystem {

struct CzImage {
  int width = 0;
  int height = 0;
  int cropX = 0;
  int cropY = 0;
  int cropWidth = 0;
  int cropHeight = 0;
  int canvasWidth = 0;
  int canvasHeight = 0;
  int anchorX = 0;
  int anchorY = 0;
  std::vector<std::uint8_t> rgba;
};

// Decode CZ0 (raw RGBA), CZ1 (palette/LZW), CZ2 (8-bit glyph/alpha LZW),
// CZ3 (interleaved delta) and CZ4 (split RGB/alpha) formats used by
// LucaSystem / AIR.
CzImage DecodeCzImage(const std::vector<std::uint8_t> &data);

// Replace CZ0-CZ4 without changing original dimensions or palette.
std::vector<std::uint8_t>
ReplaceCzImage(const std::vector<std::uint8_t> &original,
               const CzImage &replacement);

// Replace a CZ3/CZ4 image at its original dimensions, keeping the complete
// original header (including opaque extension bytes) and color depth.
std::vector<std::uint8_t>
ReplaceCzDeltaImage(const std::vector<std::uint8_t> &original,
                    const CzImage &replacement);

// Replace an alpha rectangle in an 8-bit CZ2 font atlas. Preserve the
// original palette and block boundaries; only intersecting blocks are coded.
// When recompression shrinks the atlas, pad to its original minimum length.
std::vector<std::uint8_t> PatchCz2Alpha(const std::vector<std::uint8_t> &atlas,
                                        int x, int y, int width, int height,
                                        const std::vector<std::uint8_t> &alpha);

// Copy 100-column glyph cells without scaling into a larger target cell
// grid. Preserve target palette/width and minimum encoded length.
std::vector<std::uint8_t>
AliasCz2FontAtlas(const std::vector<std::uint8_t> &source,
                  const std::vector<std::uint8_t> &target, int sourceCell,
                  int targetCell);

// Grow an indexed font atlas without changing existing palette indices.
std::vector<std::uint8_t> GrowCz2Atlas(const std::vector<std::uint8_t> &atlas,
                                       int minWidth, int minHeight);

// Rebuild a font mask using an existing CZ2 header, width and alpha palette.
std::vector<std::uint8_t>
RebuildCz2AlphaAtlas(const std::vector<std::uint8_t> &target, int height,
                     const std::vector<std::uint8_t> &alpha);

} // namespace LucaSystem
