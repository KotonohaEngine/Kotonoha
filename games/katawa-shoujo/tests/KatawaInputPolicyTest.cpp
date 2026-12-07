#include <Ddlc/DdlcAssets.hpp>
#include <DdlcRuntime.hpp>

#include <zlib.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

void require(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}

struct Pickle {
  Bytes bytes{0x80, 2};
  void byte(std::uint8_t value) { bytes.push_back(value); }
  void u32(std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8)
      byte(static_cast<std::uint8_t>(value >> shift));
  }
  void text(const std::string &value) {
    byte('X');
    u32(static_cast<std::uint32_t>(value.size()));
    bytes.insert(bytes.end(), value.begin(), value.end());
  }
};

Bytes syntheticScript() {
  Pickle pickle;
  pickle.byte('('); // root tuple
  pickle.byte('N'); // no version metadata
  pickle.byte('('); // label list
  pickle.byte('c'); // global renpy.ast.Label
  for (const char ch : std::string("renpy.ast\nLabel\n"))
    pickle.byte(static_cast<std::uint8_t>(ch));
  pickle.byte(')');
  pickle.byte(0x81); // NEWOBJ
  pickle.byte('}');  // state dictionary
  pickle.text("name");
  pickle.text("start");
  pickle.byte('s');
  pickle.text("block");
  pickle.byte('(');
  pickle.byte('l'); // empty statement list
  pickle.byte('s');
  pickle.text("parameters");
  pickle.byte('N');
  pickle.byte('s');
  pickle.text("linenumber");
  pickle.byte('K');
  pickle.byte(1);
  pickle.byte('s');
  pickle.byte('b'); // BUILD
  pickle.byte('l'); // labels
  pickle.byte('t'); // root tuple
  pickle.byte('.'); // STOP

  uLongf size = compressBound(static_cast<uLong>(pickle.bytes.size()));
  Bytes compressed(size);
  require(compress(compressed.data(), &size, pickle.bytes.data(),
                   static_cast<uLong>(pickle.bytes.size())) == Z_OK,
          "Compress synthetic Ren'Py script");
  compressed.resize(size);
  return compressed;
}

struct TempDirectory {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      ("kotonoha-katawa-input-" + std::to_string(SDL_GetPerformanceCounter()));
  TempDirectory() { std::filesystem::create_directories(path); }
  ~TempDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

} // namespace

int main() {
  try {
    TempDirectory temp;
    const auto script = syntheticScript();
    {
      std::ofstream output(temp.path / "script-a1-monday.rpyc",
                           std::ios::binary);
      output.write(reinterpret_cast<const char *>(script.data()),
                   static_cast<std::streamsize>(script.size()));
      require(bool(output), "Write synthetic Katawa script");
    }

    auto assets = std::make_shared<Kotonoha::Providers::DdlcAssets>(temp.path);
    require(assets->isKatawa() && assets->script().hasLabel("start"),
            "Synthetic script is recognized as Katawa Shoujo");
    Ddlc::GameRuntime runtime(assets);
    require(!runtime.continuousTouch(),
            "Katawa uses discrete taps in the shared Ren'Py runtime");
    const SDL_Point viewport = runtime.viewport();
    require(viewport.x == 1280 && viewport.y == 720,
            "Katawa uses the shared Ren'Py presentation viewport");
    std::cout << "Katawa input policy passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Katawa input policy: " << error.what() << '\n';
    return 1;
  }
}
