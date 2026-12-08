// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
// Universal detached game host. The launcher core spawns this executable with
// --kotonoha-detached-run <request-json>. It runs the game on its own fresh
// main thread, avoiding fork() inside a live AppKit/SwiftUI/SDL process.
#include <KotonohaLauncher/LauncherBridge.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#elif defined(__APPLE__) || defined(__linux__)
#include <fcntl.h>
#include <unistd.h>
#endif

int main(int argc, char **argv) {
#if defined(_WIN32)
  // Frontends set this path so their UI can tail the game's output live.
  if (const char *logPath = std::getenv("KOTONOHA_DETACHED_LOG")) {
    if (*logPath) {
      // A GUI-subsystem process may start with stdout/stderr FILE objects that
      // have no CRT file descriptor. _dup2(fd, _fileno(stdout)) then silently
      // fails (fileno returns -2), leaving the launch log empty. Reopen the CRT
      // streams by name so both GUI and console builds get valid descriptors.
      FILE *stream = nullptr;
      stream = std::freopen(logPath, "a", stdout);
      if (stream) {
        std::setvbuf(stream, nullptr, _IONBF, 0);
        const auto handle =
            reinterpret_cast<HANDLE>(::_get_osfhandle(::_fileno(stream)));
        if (handle != INVALID_HANDLE_VALUE)
          ::SetStdHandle(STD_OUTPUT_HANDLE, handle);
      }
      stream = std::freopen(logPath, "a", stderr);
      if (stream) {
        std::setvbuf(stream, nullptr, _IONBF, 0);
        const auto handle =
            reinterpret_cast<HANDLE>(::_get_osfhandle(::_fileno(stream)));
        if (handle != INVALID_HANDLE_VALUE)
          ::SetStdHandle(STD_ERROR_HANDLE, handle);
      }
    }
  }
#elif defined(__APPLE__) || defined(__linux__)
  // Frontends set this path so their UI can tail the game's output live.
  if (const char *logPath = std::getenv("KOTONOHA_DETACHED_LOG")) {
    if (*logPath) {
      const int fd = ::open(logPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
      if (fd >= 0) {
        ::dup2(fd, STDOUT_FILENO);
        ::dup2(fd, STDERR_FILENO);
        if (fd > STDERR_FILENO)
          ::close(fd);
      }
    }
  }
#endif
  // Redirecting stdout to a regular file switches libc to full buffering
  // (4-8 KiB), which hides live output until the game exits. Disable buffering
  // on both C and C++ standard streams so launcher UIs receive every line live.
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  std::setvbuf(stderr, nullptr, _IONBF, 0);
  std::cout.setf(std::ios::unitbuf);
  std::cerr.setf(std::ios::unitbuf);
  const char *json = nullptr;
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--kotonoha-detached-run") {
      json = argv[i + 1];
      break;
    }
  }
  if (!json) {
    if (const char *env = std::getenv("KOTONOHA_LAUNCH_REQUEST_JSON"))
      json = env;
  }
  if (!json || !*json) {
    std::fprintf(stderr, "[KotonohaGameHost] missing launch request\n");
    return 2;
  }
  KotonohaLauncherRunGameJson(json);
  return 0;
}

#if defined(_MSC_VER)
// KotonohaGameHost is linked with the Windows GUI subsystem so detached
// launches do not create a console window. MSVC's GUI CRT startup requires a
// WinMain entry point even though the shared host implementation uses argc /
// argv on every platform.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
  return main(__argc, __argv);
}
#endif
