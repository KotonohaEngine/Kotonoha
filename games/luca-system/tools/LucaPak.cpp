#include <Kotonoha/Filesystem/Adapters/StreamAdapter.hpp>
#include <Kotonoha/media/MediaDecoder.hpp>
#include <LucaSystem/BitmapFont.hpp>
#include <LucaSystem/CzImage.hpp>
#include <LucaSystem/LucaSystemAssets.hpp>
#include <LucaSystem/LucaSystemScript.hpp>
#include <LucaSystem/OpcodeTable.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
}

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string_view>

namespace {

namespace fs = std::filesystem;

const LucaSystem::PakEntry &select(const LucaSystem::PakArchive &archive,
                                   std::string_view selector) {
  const LucaSystem::PakEntry *entry = nullptr;
  if (selector.substr(0, 5) == "name:" && selector.size() > 5) {
    entry = archive.findByName(selector.substr(5));
  } else if (selector.substr(0, 3) == "id:" && selector.size() > 3) {
    uint32_t id = 0;
    const auto end = selector.data() + selector.size();
    const auto result = std::from_chars(selector.data() + 3, end, id);
    if (result.ec == std::errc{} && result.ptr == end)
      entry = archive.findById(id);
  }
  if (!entry)
    throw std::runtime_error("Unknown PAK entry: " + std::string(selector));
  return *entry;
}

struct Staging {
  fs::path directory;
  fs::path archive;
  explicit Staging(const fs::path &parent) {
    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    for (int i = 0; i < 100; ++i) {
      auto path = parent / (".lucapak-" + std::to_string(stamp) + "-" +
                            std::to_string(i));
      if (fs::create_directory(path)) {
        directory = std::move(path);
        archive = directory / "output.pak";
        return;
      }
    }
    throw std::runtime_error("Cannot create PAK staging directory");
  }

  ~Staging() {
    std::error_code ignored;
    for (auto it = payloads.rbegin(); it != payloads.rend(); ++it)
      fs::remove(*it, ignored);
    fs::remove(archive, ignored);
    fs::remove(directory, ignored);
  }

  std::vector<fs::path> payloads;
};

bool isAirScenario(std::string_view name) {
  return name.size() > 4 && name.substr(0, 4) == "seen" &&
         std::all_of(name.begin() + 4, name.end(),
                     [](char c) { return c >= '0' && c <= '9'; });
}

std::map<uint32_t, fs::path> patchAir(const LucaSystem::PakArchive &archive,
                                      Staging &staging, int argc, char **argv) {
  LucaSystem::AirMessageEdits edits;
  for (int i = 4; i < argc; i += 3) {
    const auto &entry = select(archive, argv[i]);
    if (!isAirScenario(entry.name))
      throw std::runtime_error("Not an AIR scenario: " + entry.name);
    const std::string_view offset(argv[i + 1]);
    uint32_t value = 0;
    const auto end = offset.data() + offset.size();
    const auto parsed = std::from_chars(offset.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
      throw std::runtime_error("Invalid decimal instruction offset: " +
                               std::string(offset));
    const auto text = Kotonoha::Filesystem::readLocalFile(argv[i + 2], 65535);
    if (!edits[entry.name]
             .emplace(value, std::string(text.begin(), text.end()))
             .second)
      throw std::runtime_error("Duplicate MESSAGE edit: " + entry.name +
                               " at byte " + std::to_string(value));
  }

  std::map<std::string, LucaSystem::Script> scripts;
  for (const auto &entry : archive.entries()) {
    if (isAirScenario(entry.name))
      scripts.try_emplace(entry.name, entry.name, archive.read(entry));
  }
  const auto patched = LucaSystem::PatchAirMessages(scripts, edits);
  std::map<uint32_t, fs::path> replacements;
  for (const auto &[name, bytes] : patched) {
    const auto id = archive.findByName(name)->id;
    staging.payloads.push_back(staging.directory / std::to_string(id));
    const auto &path = staging.payloads.back();
    Kotonoha::Filesystem::OutputFile file(path, std::ios::binary);
    file.write(reinterpret_cast<const char *>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (!file)
      throw std::runtime_error("Cannot stage patched scenario: " + name);
    replacements.emplace(id, path);
  }
  return replacements;
}

void requireNewFile(const fs::path &path) {
  if (fs::exists(fs::symlink_status(path)))
    throw std::runtime_error("Output already exists: " + path.string());
}

template <class T> T parseNumber(std::string_view text, int base = 10) {
  T value{};
  const auto end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, value, base);
  if (parsed.ec != std::errc{} || parsed.ptr != end)
    throw std::runtime_error("Invalid number: " + std::string(text));
  return value;
}

void writePayload(const fs::path &path, const std::vector<uint8_t> &bytes) {
  Kotonoha::Filesystem::OutputFile file(path, std::ios::binary);
  file.write(reinterpret_cast<const char *>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  file.close();
  if (!file)
    throw std::runtime_error("Cannot stage payload: " + path.string());
}

void writePak(const LucaSystem::PakArchive &archive, const fs::path &path,
              const std::map<uint32_t, fs::path> &replacements) {
  Kotonoha::Filesystem::OutputFile file(path, std::ios::binary);
  if (!file)
    throw std::runtime_error("Cannot open staged PAK");
  archive.repack(file, replacements);
  file.close();
  if (!file)
    throw std::runtime_error("Cannot close staged PAK");
}

// Same-length raw payload edits work with any structurally valid LucaSystem
// script. We never interpret game-specific opcode operands or move branch PCs.
std::map<uint32_t, fs::path> patchRaw(const LucaSystem::PakArchive &archive,
                                      Staging &staging, int argc, char **argv) {
  std::map<uint32_t, std::map<uint32_t, std::vector<uint8_t>>> edits;
  for (int i = 4; i < argc; i += 3) {
    const auto &entry = select(archive, argv[i]);
    const auto offset = parseNumber<uint32_t>(argv[i + 1]);
    const auto payload =
        Kotonoha::Filesystem::readLocalFile(argv[i + 2], 65535);
    if (!edits[entry.id].emplace(offset, payload).second)
      throw std::runtime_error("Duplicate raw instruction edit: " + entry.name +
                               " at byte " + std::to_string(offset));
  }

  std::map<uint32_t, fs::path> replacements;
  for (const auto &[id, changes] : edits) {
    const auto *entry = archive.findById(id);
    if (!entry)
      throw std::runtime_error("Missing PAK entry ID " + std::to_string(id));
    LucaSystem::Script script(entry->name, archive.read(*entry));
    if (!script.valid())
      throw std::runtime_error(entry->name + ": " + script.error());
    const auto patched = script.replaceRawAtOffsets(changes);
    const auto path = staging.directory / ("raw-" + std::to_string(id));
    staging.payloads.push_back(path);
    writePayload(path, patched);
    replacements.emplace(id, path);
  }
  return replacements;
}

LucaSystem::ScriptBranchProfile parseProfile(std::string_view name) {
  using P = LucaSystem::ScriptBranchProfile;
  return name == "air" ? P::Air
       : name == "modern" ? P::Modern
       : name == "sp" ? P::SummerPockets
       : name == "cartagra" ? P::Cartagra
       : name == "lbee" ? P::LittleBusters
       : throw std::runtime_error("Unknown script profile");
}

std::string hexText(std::string_view value) {
  constexpr char digits[] = "0123456789abcdef";
  std::string result;
  result.reserve(value.size() * 2);
  for (unsigned char c : value) {
    result.push_back(digits[c >> 4]);
    result.push_back(digits[c & 15]);
  }
  return result;
}

std::string unhexText(std::string_view value) {
  if (value.size() % 2 || value.size() > 2 * 65535)
    throw std::runtime_error("Invalid hex dialogue length");
  std::string result;
  result.reserve(value.size() / 2);
  for (size_t i = 0; i < value.size(); i += 2)
    result.push_back(static_cast<char>(parseNumber<unsigned>(
        value.substr(i, 2), 16)));
  return result;
}

void exportProfileText(char **argv) {
  const LucaSystem::PakArchive archive(argv[2]);
  const auto profile = parseProfile(argv[3]);
  const auto catalog = Kotonoha::Filesystem::readLocalFile(argv[4], 65536);
  const auto opcodes = LucaSystem::OpcodeTable::parse(
      std::string(catalog.begin(), catalog.end()));
  const auto destination = fs::absolute(argv[5]);
  requireNewFile(destination);
  Staging staging(destination.parent_path());
  Kotonoha::Filesystem::OutputFile output(staging.archive, std::ios::binary);
  if (!output)
    throw std::runtime_error("Cannot open dialogue export");
  output << "id\toffset\tfield\topcode\tscenario_hex\tsource_hex\ttarget_hex\n";
  size_t exported = 0, skipped = 0;
  for (const auto &entry : archive.entries()) {
    const LucaSystem::Script script(entry.name, archive.read(entry));
    if (!script.valid()) {
      ++skipped;
      std::cerr << "Unparsed scenario " << entry.id << ": "
                << script.error() << '\n';
      continue;
    }
    for (const auto &ins : script.instructions()) {
      try {
        const auto dialogues = LucaSystem::ReadProfileDialogues(ins, opcodes,
                                                                 profile);
        for (size_t field = 0; field < dialogues.size(); ++field) {
          const auto &dialogue = dialogues[field];
          output << entry.id << '\t' << ins.pos << '\t' << field << '\t'
                 << opcodes.name(ins.opcode) << '\t' << hexText(entry.name)
                 << '\t' << hexText(dialogue.source) << '\t'
                 << hexText(dialogue.target) << '\n';
          ++exported;
        }
      } catch (const std::exception &e) {
        ++skipped;
        std::cerr << "Unparsed dialogue " << entry.id << ':' << ins.pos
                  << ": " << e.what() << '\n';
      }
    }
  }
  output.close();
  if (!output)
    throw std::runtime_error("Cannot write dialogue export");
  requireNewFile(destination);
  fs::rename(staging.archive, destination);
  std::cout << "Exported " << exported << " dialogue rows; skipped "
            << skipped << " malformed entries/fields\n";
}

std::map<uint32_t, fs::path>
patchProfile(const LucaSystem::PakArchive &archive, Staging &staging,
             int argc, char **argv, bool textMode) {
  const auto profile = parseProfile(argv[4]);
  const auto catalog = Kotonoha::Filesystem::readLocalFile(argv[5], 65536);
  const auto opcodes = LucaSystem::OpcodeTable::parse(
      std::string(catalog.begin(), catalog.end()));
  if (!archive.named())
    throw std::runtime_error("Profile relocation requires named scripts");
  LucaSystem::ProfileRawEdits edits;
  LucaSystem::ProfileFieldEdits textEdits;
  std::map<std::string, LucaSystem::Script> scripts;
  for (const auto &entry : archive.entries()) {
    if (entry.name.empty() ||
        !scripts.try_emplace(entry.name, entry.name, archive.read(entry)).second)
      throw std::runtime_error("Missing or duplicate script name");
  }
  if (std::string_view(argv[1]) == "patch-text-file") {
    std::ifstream input(argv[6], std::ios::binary);
    if (!input)
      throw std::runtime_error("Cannot open dialogue edit manifest");
    std::string line;
    if (!std::getline(input, line))
      throw std::runtime_error("Empty dialogue edit manifest");
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    const bool legacy = line == "id\toffset\tsource_hex\ttarget_hex";
    if (!legacy && line != "id\toffset\tfield\tsource_hex\tcurrent_hex\ttarget_hex")
      throw std::runtime_error("Invalid dialogue edit manifest header");
    const size_t count = legacy ? 4 : 6;
    while (std::getline(input, line)) {
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      std::array<std::string_view, 6> columns{};
      std::string_view remaining(line);
      for (size_t i = 0; i < count; ++i) {
        const auto tab = remaining.find('\t');
        if ((i + 1 < count && tab == std::string_view::npos) ||
            (i + 1 == count && tab != std::string_view::npos))
          throw std::runtime_error("Invalid dialogue edit manifest row");
        columns[i] = remaining.substr(0, tab);
        if (i + 1 < count)
          remaining.remove_prefix(tab + 1);
      }
      const auto id = parseNumber<uint32_t>(columns[0]);
      const auto offset = parseNumber<uint32_t>(columns[1]);
      const auto field = legacy ? size_t(0) : parseNumber<size_t>(columns[2]);
      const auto *entry = archive.findById(id);
      if (!entry)
        throw std::runtime_error("Unknown dialogue entry");
      const auto &script = scripts.at(entry->name);
      const auto index = LucaSystem::FindInstructionAtOffset(
          script.instructions(), offset);
      if (!script.valid() || !index)
        throw std::runtime_error("Invalid dialogue manifest offset");
      const auto dialogues = LucaSystem::ReadProfileDialogues(
          script.instructions()[*index], opcodes, profile);
      if (field >= dialogues.size() ||
          dialogues[field].source != unhexText(columns[legacy ? 2 : 3]) ||
          (!legacy && dialogues[field].target != unhexText(columns[4])))
        throw std::runtime_error("Dialogue source or target changed since export");
      if (!textEdits[entry->name][offset]
               .emplace(field, unhexText(columns[count - 1])).second)
        throw std::runtime_error("Duplicate dialogue edit");
    }
    if (input.bad() || textEdits.empty())
      throw std::runtime_error("Empty or unreadable dialogue manifest");
  } else {
    for (int i = 6; i < argc; i += 3) {
      const auto &entry = select(archive, argv[i]);
      const auto offset = parseNumber<uint32_t>(argv[i + 1]);
      auto payload = Kotonoha::Filesystem::readLocalFile(argv[i + 2], 65535);
      const bool inserted = textMode
          ? textEdits[entry.name][offset].emplace(
                0, std::string(payload.begin(), payload.end())).second
          : edits[entry.name].emplace(offset, std::move(payload)).second;
      if (!inserted)
        throw std::runtime_error("Duplicate profile edit");
    }
  }
  const auto patched =
      textMode ? LucaSystem::PatchProfileFields(scripts, textEdits, opcodes, profile)
               : LucaSystem::PatchProfileRaw(scripts, edits, opcodes, profile);
  std::map<uint32_t, fs::path> replacements;
  for (const auto &[scenario, bytes] : patched) {
    const auto id = archive.findByName(scenario)->id;
    const auto path = staging.directory / ("profile-" + std::to_string(id));
    staging.payloads.push_back(path);
    writePayload(path, bytes);
    replacements.emplace(id, path);
  }
  return replacements;
}

void changeGlyph(char **argv, bool add) {
  const LucaSystem::PakArchive atlas(argv[2]);
  const auto &atlasEntry = select(atlas, argv[3]);
  const LucaSystem::PakArchive metrics(argv[4]);
  const auto &metricsEntry = select(metrics, argv[5]);
  const auto destination = fs::absolute(argv[6]).lexically_normal();
  requireNewFile(destination);
  const bool samePak = fs::equivalent(atlas.path(), metrics.path());
  if (samePak ? atlasEntry.id == metricsEntry.id
              : atlas.path().filename() == metrics.path().filename())
    throw std::runtime_error("Font inputs collide in the overlay");
  const std::string_view unicode(argv[7]);
  if (unicode.substr(0, 2) != "U+")
    throw std::runtime_error("Expected a hexadecimal codepoint: U+XXXX");
  const auto cp = parseNumber<uint32_t>(unicode.substr(2), 16);
  if (cp > 0xffff || (cp >= 0xd800 && cp <= 0xdfff))
    throw std::runtime_error("Luca font glyph must be a BMP Unicode scalar");
  LucaSystem::BitmapFont font(metrics.read(metricsEntry));
  const auto x = parseNumber<int>(argv[9]);
  const auto y = parseNumber<int>(argv[10]);
  const auto width = parseNumber<int>(argv[11]);
  const auto advance = parseNumber<int>(argv[12]);
  if (add)
    font.appendGlyph(cp, x, y, width, advance);
  else
    font.setGlyphMetrics(cp, x, y, width, advance);
  const auto glyph = *font.glyph(cp);
  const auto image = Kotonoha::MediaDecoder::decodePicture(
      Kotonoha::Filesystem::readLocalFile(argv[8], 16 * 1024 * 1024));
  const auto size = font.cellSize();
  if (!image || image->w != size || image->h != size)
    throw std::runtime_error("Glyph image must match the atlas cell size: " +
                             std::to_string(size));
  const Kotonoha::SurfacePtr rgba(
      SDL_ConvertSurface(image.get(), SDL_PIXELFORMAT_RGBA32));
  if (!rgba)
    throw std::runtime_error(SDL_GetError());
  std::vector<uint8_t> alpha;
  alpha.reserve(size_t(size) * size);
  for (int y = 0; y < size; ++y) {
    const auto *row =
        static_cast<const uint8_t *>(rgba->pixels) + size_t(y) * rgba->pitch;
    for (int x = 0; x < size; ++x)
      alpha.push_back(row[x * 4 + 3]);
  }
  auto atlasBytes = atlas.read(atlasEntry);
  if (add)
    atlasBytes =
        LucaSystem::GrowCz2Atlas(atlasBytes, glyph.x + size, glyph.y + size);
  const auto patchedAtlas = LucaSystem::PatchCz2Alpha(
      atlasBytes, glyph.x, glyph.y, size, size, alpha);

  Staging staging(destination.parent_path());
  const auto overlay = staging.directory / "overlay";
  const auto atlasPayload = staging.directory / "atlas";
  const auto metricsPayload = staging.directory / "metrics";
  staging.payloads = {atlasPayload, metricsPayload, overlay};
  fs::create_directory(overlay);
  writePayload(atlasPayload, patchedAtlas);
  writePayload(metricsPayload, font.bytes());
  const auto atlasOutput = overlay / atlas.path().filename();
  staging.payloads.push_back(atlasOutput);
  std::map<uint32_t, fs::path> replacements{{atlasEntry.id, atlasPayload}};
  if (samePak)
    replacements.emplace(metricsEntry.id, metricsPayload);
  writePak(atlas, atlasOutput, replacements);
  if (!samePak) {
    const auto metricsOutput = overlay / metrics.path().filename();
    staging.payloads.push_back(metricsOutput);
    writePak(metrics, metricsOutput, {{metricsEntry.id, metricsPayload}});
  }
  requireNewFile(destination);
  fs::rename(overlay, destination);
  std::cout << "Repacked font glyph " << unicode << " into " << destination
            << '\n';
}

void createFont(char **argv) {
  const LucaSystem::PakArchive archive(argv[2]);
  const auto &info = select(archive, argv[3]);
  const auto &atlas = select(archive, argv[4]);
  if (info.id == atlas.id)
    throw std::runtime_error("Expected distinct font info and atlas entries");
  const auto destination = fs::absolute(argv[7]);
  requireNewFile(destination);
  const LucaSystem::BitmapFont target(archive.read(info));
  const int cell = target.cellSize();
  if (cell <= 0 || cell > 255 || target.nominalSize() <= 0)
    throw std::runtime_error("Invalid target font geometry");
  const auto originalAtlas = archive.read(atlas);
  const auto originalImage = LucaSystem::DecodeCzImage(originalAtlas);
  const int width = originalImage.width;
  if (width < 100 * cell)
    throw std::runtime_error("Target atlas is narrower than 100 cells");
  const auto text = Kotonoha::Filesystem::readLocalFile(argv[6], 1024 * 1024);
  std::vector<uint32_t> chars{' '};
  std::vector<bool> seen(65536);
  seen[' '] = true;
  const char *next = reinterpret_cast<const char *>(text.data());
  size_t left = text.size();
  while (left) {
    const auto before = left;
    const auto cp = SDL_StepUTF8(&next, &left);
    if (cp == SDL_INVALID_UNICODE_CODEPOINT && before - left != 3)
      throw std::runtime_error("Invalid UTF-8 charset");
    if (cp == 0xfeff || cp == '\r' || cp == '\n')
      continue;
    if (cp == 0 || cp >= 65536 || (cp >= 0xd800 && cp <= 0xdfff))
      throw std::runtime_error("Luca font requires BMP Unicode characters");
    if (!seen[cp]) {
      seen[cp] = true;
      chars.push_back(cp);
    }
  }
  const auto height = ((chars.size() + 99) / 100) * size_t(cell);
  if (height > UINT16_MAX || height * size_t(width) > 128 * 1024 * 1024)
    throw std::runtime_error("Rebuilt font atlas exceeds safety limit");
  std::vector<uint8_t> alpha(height * width);
  std::vector<LucaSystem::BitmapFont::GlyphDefinition> definitions;
  definitions.reserve(chars.size());
  Kotonoha::TTFSession session;
  const Kotonoha::FontPtr font(TTF_OpenFont(argv[5], float(target.nominalSize())));
  if (!font)
    throw std::runtime_error(SDL_GetError());
  for (size_t i = 0; i < chars.size(); ++i) {
    const auto cp = chars[i];
    int minx = 0, maxx = 0, miny = 0, maxy = 0, advance = 0;
    if (!TTF_FontHasGlyph(font.get(), cp) ||
        !TTF_GetGlyphMetrics(font.get(), cp, &minx, &maxx, &miny, &maxy,
                             &advance))
      throw std::runtime_error("Font missing codepoint " + std::to_string(cp));
    if (cp == ' ') {
      definitions.push_back({cp, 0, 0, 0, advance});
      continue;
    }
    const Kotonoha::SurfacePtr surface(
        TTF_RenderGlyph_Blended(font.get(), cp, SDL_Color{255, 255, 255, 255}));
    if (!surface)
      throw std::runtime_error(SDL_GetError());
    const Kotonoha::SurfacePtr rgba(
        SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32));
    if (!rgba)
      throw std::runtime_error(SDL_GetError());
    int x0 = rgba->w, y0 = rgba->h, x1 = 0, y1 = 0;
    const auto pixelAlpha = [&](int x, int y) {
      return static_cast<const uint8_t *>(rgba->pixels)
          [size_t(y) * rgba->pitch + size_t(x) * 4 + 3];
    };
    for (int y = 0; y < rgba->h; ++y)
      for (int x = 0; x < rgba->w; ++x)
        if (pixelAlpha(x, y)) {
          x0 = std::min(x0, x); y0 = std::min(y0, y);
          x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1);
        }
    if (x1 <= x0 || y1 <= y0) {
      definitions.push_back({cp, 0, 0, 0, advance});
      continue;
    }
    if (x1 - x0 > cell || y1 - y0 > cell)
      throw std::runtime_error("Glyph does not fit target cell: " +
                               std::to_string(cp));
    const auto dx = (i % 100) * cell;
    const auto dy = (i / 100) * cell;
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x)
        alpha[(dy + y - y0) * width + dx + x - x0] = pixelAlpha(x, y);
    definitions.push_back({cp, minx + x0, y0, x1 - x0, advance});
  }
  const auto metrics = LucaSystem::BitmapFont::rebuild(target, definitions);
  const auto rebuilt = LucaSystem::RebuildCz2AlphaAtlas(
      originalAtlas, static_cast<int>(height), alpha);
  Staging staging(destination.parent_path());
  const auto infoPath = staging.directory / "info";
  const auto atlasPath = staging.directory / "atlas";
  staging.payloads = {infoPath, atlasPath};
  writePayload(infoPath, metrics.bytes());
  writePayload(atlasPath, rebuilt);
  writePak(archive, staging.archive,
           {{info.id, infoPath}, {atlas.id, atlasPath}});
  requireNewFile(destination);
  fs::rename(staging.archive, destination);
  std::cout << "Rebuilt " << chars.size() << " font glyphs\n";
}

void adjustFont(char **argv, int argc) {
  const LucaSystem::PakArchive archive(argv[2]);
  const auto &entry = select(archive, argv[3]);
  const auto text = Kotonoha::Filesystem::readLocalFile(argv[4], 1024 * 1024);
  std::vector<uint32_t> chars;
  const char *next = reinterpret_cast<const char *>(text.data());
  size_t left = text.size();
  while (left) {
    const auto before = left;
    const auto cp = SDL_StepUTF8(&next, &left);
    if (cp == SDL_INVALID_UNICODE_CODEPOINT && before - left != 3)
      throw std::runtime_error("Invalid UTF-8 charset");
    if (cp != 0xfeff && cp != '\r' && cp != '\n')
      chars.push_back(cp);
  }
  if (chars.empty())
    throw std::runtime_error("Empty font charset");
  LucaSystem::BitmapFont font(archive.read(entry));
  const auto destination = fs::absolute(argv[8]);
  requireNewFile(destination);
  font.adjustMetrics(chars, parseNumber<int>(argv[5]),
                     parseNumber<int>(argv[6]), parseNumber<int>(argv[7]),
                     argc == 10 ? std::optional<int>(parseNumber<int>(argv[9]))
                                : std::nullopt);
  Staging staging(destination.parent_path());
  const auto payload = staging.directory / "metrics";
  staging.payloads.push_back(payload);
  writePayload(payload, font.bytes());
  writePak(archive, staging.archive, {{entry.id, payload}});
  requireNewFile(destination);
  fs::rename(staging.archive, destination);
}

void aliasFont(char **argv) {
  const LucaSystem::PakArchive archive(argv[2]);
  const auto &srcInfo = select(archive, argv[3]);
  const auto &srcAtlas = select(archive, argv[4]);
  const auto &dstInfo = select(archive, argv[5]);
  const auto &dstAtlas = select(archive, argv[6]);
  if (srcInfo.id == srcAtlas.id || srcInfo.id == dstInfo.id ||
      srcInfo.id == dstAtlas.id || srcAtlas.id == dstInfo.id ||
      srcAtlas.id == dstAtlas.id || dstInfo.id == dstAtlas.id)
    throw std::runtime_error("Font alias requires four different entries");
  const auto destination = fs::absolute(argv[7]);
  requireNewFile(destination);
  const LucaSystem::BitmapFont source(archive.read(srcInfo));
  const LucaSystem::BitmapFont target(archive.read(dstInfo));
  const auto metrics = source.aliasFor(target);
  const auto atlas = LucaSystem::AliasCz2FontAtlas(
      archive.read(srcAtlas), archive.read(dstAtlas), source.cellSize(),
      target.cellSize());
  const auto image = LucaSystem::DecodeCzImage(atlas);
  if (!metrics.fitsAtlas(image.width, image.height))
    throw std::runtime_error("Font alias atlas does not fit source glyphs");
  Staging staging(destination.parent_path());
  const auto infoPath = staging.directory / "info";
  const auto atlasPath = staging.directory / "atlas";
  staging.payloads = {infoPath, atlasPath};
  writePayload(infoPath, metrics.bytes());
  writePayload(atlasPath, atlas);
  writePak(archive, staging.archive,
           {{dstInfo.id, infoPath}, {dstAtlas.id, atlasPath}});
  requireNewFile(destination);
  fs::rename(staging.archive, destination);
}

std::vector<uint8_t> encodePng(const LucaSystem::CzImage &image) {
  struct FreeCodec {
    void operator()(AVCodecContext *p) const { avcodec_free_context(&p); }
  };
  struct FreeFrame {
    void operator()(AVFrame *p) const { av_frame_free(&p); }
  };
  struct FreePacket {
    void operator()(AVPacket *p) const { av_packet_free(&p); }
  };
  const auto *encoder = avcodec_find_encoder(AV_CODEC_ID_PNG);
  if (!encoder)
    throw std::runtime_error("FFmpeg PNG encoder unavailable");
  std::unique_ptr<AVCodecContext, FreeCodec> codec(
      avcodec_alloc_context3(encoder));
  std::unique_ptr<AVFrame, FreeFrame> frame(av_frame_alloc());
  std::unique_ptr<AVPacket, FreePacket> packet(av_packet_alloc());
  if (!codec || !frame || !packet)
    throw std::bad_alloc();
  codec->width = image.width;
  codec->height = image.height;
  codec->pix_fmt = AV_PIX_FMT_RGBA;
  codec->time_base = AVRational{1, 1};
  if (avcodec_open2(codec.get(), encoder, nullptr) < 0)
    throw std::runtime_error("Cannot initialize PNG encoder");
  frame->format = codec->pix_fmt;
  frame->width = codec->width;
  frame->height = codec->height;
  if (av_frame_get_buffer(frame.get(), 32) < 0)
    throw std::runtime_error("Cannot allocate PNG frame");
  for (int y = 0; y < image.height; ++y)
    std::memcpy(frame->data[0] + size_t(y) * frame->linesize[0],
                image.rgba.data() + size_t(y) * image.width * 4,
                size_t(image.width) * 4);
  if (avcodec_send_frame(codec.get(), frame.get()) < 0 ||
      avcodec_receive_packet(codec.get(), packet.get()) < 0 ||
      packet->size <= 0)
    throw std::runtime_error("Cannot encode PNG frame");
  return {packet->data, packet->data + packet->size};
}

void extractImages(const LucaSystem::PakArchive &archive, const fs::path &dest,
                   const LucaSystem::PakEntry *single) {
  requireNewFile(dest);
  Staging staging(dest.parent_path());
  if (single) {
    writePayload(staging.archive,
                 encodePng(LucaSystem::DecodeCzImage(archive.read(*single))));
    requireNewFile(dest);
    fs::rename(staging.archive, dest);
    return;
  }
  const auto output = staging.directory / "images";
  fs::create_directory(output);
  staging.payloads.push_back(output);
  size_t count = 0;
  for (const auto &entry : archive.entries()) {
    if (entry.length < 4)
      continue;
    auto stream = archive.openEntry(entry);
    std::array<uint8_t, 4> magic{};
    if (stream->read(magic.data(), magic.size()) != magic.size() ||
        magic[0] != 'C' || magic[1] != 'Z' ||
        magic[2] < '0' || magic[2] > '4')
      continue;
    const auto path = output / (std::to_string(entry.id) + ".png");
    staging.payloads.push_back(path);
    writePayload(path, encodePng(LucaSystem::DecodeCzImage(archive.read(entry))));
    ++count;
  }
  if (!count)
    throw std::runtime_error("No CZ images found");
  requireNewFile(dest);
  fs::rename(output, dest);
  std::cout << "Exported " << count << " PNG images\n";
}

void extractAudioBatch(char **argv) {
  const Kotonoha::Providers::LucaSystemAssets assets(argv[2], {});
  const std::string kind(argv[3]);
  if (kind != "voice" && kind != "bgm" && kind != "se")
    throw std::runtime_error("Expected voice, bgm or se");
  const auto destination = fs::absolute(argv[4]);
  requireNewFile(destination);
  Staging staging(destination.parent_path());
  const auto output = staging.directory / "audio";
  fs::create_directory(output);
  staging.payloads.push_back(output);
  size_t count = 0;
  for (const auto &id : assets.listAsset(kind + ":")) {
    const auto number = parseNumber<uint32_t>(
        std::string_view(id).substr(kind.size() + 1));
    const auto clips = kind == "voice" ? assets.voiceClipCount(number) : 1;
    for (size_t i = 0; i < clips; ++i) {
      const auto logical = kind == "voice" ? id + ":" + std::to_string(i) : id;
      const auto bytes = assets.read(logical);
      const bool ogg = bytes.size() >= 4 &&
                       std::memcmp(bytes.data(), "OggS", 4) == 0;
      const bool wav = bytes.size() >= 12 &&
                       std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
                       std::memcmp(bytes.data() + 8, "WAVE", 4) == 0;
      const auto file = output / (std::to_string(number) + "_" +
                                 std::to_string(i) +
                                 (ogg ? ".ogg" : wav ? ".wav" : ".bin"));
      staging.payloads.push_back(file);
      writePayload(file, bytes);
      ++count;
    }
  }
  if (!count)
    throw std::runtime_error("No audio entries found");
  requireNewFile(destination);
  fs::rename(output, destination);
  std::cout << "Exported " << count << " native audio clips\n";
}

void replaceImage(char **argv) {
  const LucaSystem::PakArchive archive(argv[2]);
  const auto &entry = select(archive, argv[3]);
  const auto destination = fs::absolute(argv[5]);
  requireNewFile(destination);
  const auto surface = Kotonoha::MediaDecoder::decodePicture(
      Kotonoha::Filesystem::readLocalFile(argv[4], 128 * 1024 * 1024));
  if (!surface)
    throw std::runtime_error("Cannot decode replacement image");
  const Kotonoha::SurfacePtr rgba(
      SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32));
  if (!rgba)
    throw std::runtime_error(SDL_GetError());
  LucaSystem::CzImage image;
  image.width = rgba->w;
  image.height = rgba->h;
  for (int y = 0; y < rgba->h; ++y) {
    const auto *row =
        static_cast<const uint8_t *>(rgba->pixels) + size_t(y) * rgba->pitch;
    image.rgba.insert(image.rgba.end(), row, row + size_t(rgba->w) * 4);
  }
  const auto payload = LucaSystem::ReplaceCzImage(archive.read(entry), image);
  Staging staging(destination.parent_path());
  const auto path = staging.directory / "image.cz";
  staging.payloads.push_back(path);
  writePayload(path, payload);
  writePak(archive, staging.archive, {{entry.id, path}});
  requireNewFile(destination);
  fs::rename(staging.archive, destination);
}

void usage(std::ostream &output) {
  output << "Usage: LucaPak list INPUT.pak\n"
            "       LucaPak movie-extract GAME_DIR movie:NAME_OR_ID OUTPUT.webm\n"
            "       LucaPak replace-image INPUT.pak SELECTOR IMAGE.png OUTPUT.pak\n"
            "       LucaPak image-extract INPUT.pak SELECTOR OUTPUT.png\n"
            "       LucaPak image-extract-all INPUT.pak OUTPUT_DIR\n"
            "       LucaPak audio-extract-all GAME_DIR voice|bgm|se OUTPUT_DIR\n"
            "       LucaPak audio-extract GAME_DIR voice:ID[:CLIP]|bgm:ID|se:ID OUTPUT\n"
            "       LucaPak font-alias INPUT.pak SRC_INFO SRC_ATLAS DST_INFO DST_ATLAS OUTPUT.pak\n"
            "       LucaPak font-create INPUT.pak INFO_SELECTOR ATLAS_SELECTOR FONT_FILE CHARSET_UTF8 OUTPUT.pak\n"
            "       LucaPak font-adjust INPUT.pak INFO_SELECTOR CHARSET_UTF8 X_OFFSET Y_OFFSET ADVANCE_OFFSET OUTPUT.pak [ABSOLUTE_Y]\n"
            "       LucaPak repack INPUT.pak OUTPUT.pak"
            " [name:NAME|id:ID FILE]...\n"
            "       LucaPak patch-air SCRIPT.PAK OUTPUT.pak"
            " {name:SCENARIO|id:ID OFFSET UTF8_FILE}...\n"
            "       LucaPak patch-profile SCRIPT.PAK OUTPUT.pak PROFILE OPCODE.txt"
            " {SELECTOR OFFSET RAW_PAYLOAD_FILE}...\n"
            "       LucaPak patch-text SCRIPT.PAK OUTPUT.pak PROFILE OPCODE.txt"
            " {SELECTOR OFFSET UTF8_FILE}...\n"
            "       LucaPak text-export SCRIPT.PAK PROFILE OPCODE.txt OUTPUT.tsv\n"
            "       LucaPak patch-text-file SCRIPT.PAK OUTPUT.pak PROFILE OPCODE.txt EDITS.tsv\n"
            "       LucaPak patch-raw SCRIPT.PAK OUTPUT.pak"
            " {name:SCENARIO|id:ID OFFSET RAW_PAYLOAD_FILE}...\n"
            "       LucaPak {edit-glyph|add-glyph} ATLAS.pak SELECTOR"
            " INFO.pak SELECTOR"
            " OVERLAY_DIR U+XXXX GLYPH.png X Y WIDTH ADVANCE\n";
}

} // namespace

int main(int argc, char **argv) {
  const std::string_view command = argc > 1 ? argv[1] : "";
  if (command == "--help" && argc == 2) {
    usage(std::cout);
    return 0;
  }
  const bool list = command == "list" && argc == 3;
  const bool movie = command == "movie-extract" && argc == 5;
  const bool image = command == "replace-image" && argc == 6;
  const bool extractImage = command == "image-extract" && argc == 5;
  const bool extractAllImages = command == "image-extract-all" && argc == 4;
  const bool extractAllAudio = command == "audio-extract-all" && argc == 5;
  const bool audio = command == "audio-extract" && argc == 5;
  const bool alias = command == "font-alias" && argc == 8;
  const bool create = command == "font-create" && argc == 8;
  const bool adjust = command == "font-adjust" && (argc == 9 || argc == 10);
  const bool repack = command == "repack" && argc >= 4 && (argc - 4) % 2 == 0;
  const bool patch = command == "patch-air" && argc >= 7 && (argc - 4) % 3 == 0;
  const bool raw = command == "patch-raw" && argc >= 7 && (argc - 4) % 3 == 0;
  const bool textExport = command == "text-export" && argc == 6;
  const bool profile = ((command == "patch-profile" || command == "patch-text") &&
                        argc >= 9 && (argc - 6) % 3 == 0) ||
                       (command == "patch-text-file" && argc == 7);
  const bool glyph =
      (command == "edit-glyph" || command == "add-glyph") && argc == 13;
  if (!list && !repack && !patch && !raw && !glyph && !movie && !image &&
      !audio && !alias && !profile && !extractImage && !extractAllImages &&
      !extractAllAudio && !adjust && !create && !textExport) {
    usage(std::cerr);
    return 2;
  }

  try {
    if (textExport) {
      exportProfileText(argv);
      return 0;
    }
    if (extractAllAudio) {
      extractAudioBatch(argv);
      return 0;
    }
    if (extractImage || extractAllImages) {
      const LucaSystem::PakArchive archive(argv[2]);
      const auto *entry = extractImage ? &select(archive, argv[3]) : nullptr;
      extractImages(archive, fs::absolute(argv[extractImage ? 4 : 3]), entry);
      return 0;
    }
    if (create) {
      createFont(argv);
      return 0;
    }
    if (adjust) {
      adjustFont(argv, argc);
      return 0;
    }
    if (alias) {
      aliasFont(argv);
      return 0;
    }
    if (image) {
      replaceImage(argv);
      return 0;
    }
    if (movie || audio) {
      const std::string id(argv[3]);
      if (movie ? id.rfind("movie:", 0) != 0
                : (id.rfind("voice:", 0) != 0 && id.rfind("bgm:", 0) != 0 &&
                   id.rfind("se:", 0) != 0))
        throw std::runtime_error("Invalid media resource selector");
      const Kotonoha::Providers::LucaSystemAssets assets(argv[2], {});
      const auto size = assets.dumpAsset(id, argv[4]);
      std::cout << "Extracted " << size << " media bytes\n";
      return 0;
    }
    if (glyph) {
      changeGlyph(argv, command == "add-glyph");
      return 0;
    }
    const LucaSystem::PakArchive archive(argv[2]);
    if (list) {
      for (const auto &entry : archive.entries())
        std::cout << entry.id << '\t' << entry.length << '\t' << entry.name
                  << '\n';
      return std::cout ? 0 : 1;
    }
    const auto destination = fs::absolute(argv[3]);
    requireNewFile(destination);
    Staging staging(destination.parent_path());
    auto replacements = patch ? patchAir(archive, staging, argc, argv)
                        : raw ? patchRaw(archive, staging, argc, argv)
                        : profile ? patchProfile(archive, staging, argc, argv,
                                                 command != "patch-profile")
                              : std::map<uint32_t, fs::path>{};
    for (int i = 4; repack && i < argc; i += 2) {
      const auto &entry = select(archive, argv[i]);
      if (!replacements.emplace(entry.id, argv[i + 1]).second)
        throw std::runtime_error("Duplicate replacement: " +
                                 std::to_string(entry.id));
    }
    writePak(archive, staging.archive, replacements);
    requireNewFile(destination);
    fs::rename(staging.archive, destination);
    std::cout << "Repacked " << archive.fileCount() << " entries ("
              << replacements.size() << " replaced)\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "LucaPak: " << error.what() << '\n';
    return 1;
  }
}
