#include "Ddlc/Python.hpp"

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <stdexcept>

int main() {
  try {
    if (!std::filesystem::is_regular_file("/lib/python314.zip"))
      throw std::runtime_error(
          "preloaded /lib/python314.zip is unavailable");
    errno = 0;
    std::FILE *stdlib = std::fopen("/lib/python314.zip", "rb");
    if (!stdlib)
      throw std::runtime_error("C fopen of /lib/python314.zip failed: errno " +
                               std::to_string(errno));
    const int seekResult = std::fseek(stdlib, 0, SEEK_END);
    const long stdlibSize = std::ftell(stdlib);
    std::fclose(stdlib);
    if (seekResult != 0 || stdlibSize <= 0)
      throw std::runtime_error(
          "C stdlib archive seek/size check failed: errno " +
          std::to_string(errno));
    Ddlc::Interp python;
    python.exec(
      "import copy, hashlib, math, random, zlib\n"
        "assert copy.copy([1, 2]) == [1, 2]\n"
        "assert hashlib.md5(b'a\\0b').hexdigest() == "
        "'70350f6027bce3713f6b76473084309b'\n"
        "assert math.floor(math.pi * 100) == 314\n"
        "assert isinstance(random.randint(1, 1), int)\n"
        "assert zlib.decompress(zlib.compress(b'kotonoha')) == b'kotonoha'\n"
        "assert sum(x * x for x in range(5)) == 30\n");
    std::cout << "DdlcPythonWasmSelfTest: CPython 3.14 and stdlib OK\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "DdlcPythonWasmSelfTest: " << error.what() << '\n';
    return 1;
  }
}
