// Standalone diagnostic: use the same wasm FFmpeg libraries as the game,
// without SDL, the AssetProvider or the browser media fallback.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/mem.h>
}

namespace {
int neverInterrupt(void *) { return 0; }

struct Bytes {
  std::vector<unsigned char> data;
  std::size_t offset = 0;
};

int readFixture(void *opaque, unsigned char *buffer, int size) {
  auto *file = static_cast<std::FILE *>(opaque);
  const auto count = std::fread(buffer, 1, size, file);
  return count ? static_cast<int>(count) : AVERROR_EOF;
}

int readMemory(void *opaque, unsigned char *buffer, int size) {
  auto &source = *static_cast<Bytes *>(opaque);
  const auto take = std::min<std::size_t>(size, source.data.size() - source.offset);
  if (!take) return AVERROR_EOF;
  std::memcpy(buffer, source.data.data() + source.offset, take);
  source.offset += take;
  return static_cast<int>(take);
}

int64_t seekMemory(void *opaque, int64_t position, int whence) {
  auto &source = *static_cast<Bytes *>(opaque);
  if (whence & AVSEEK_SIZE) return source.data.size();
  const int64_t base = whence == SEEK_CUR ? source.offset :
                       whence == SEEK_END ? source.data.size() : 0;
  const auto target = base + position;
  if (target < 0 || static_cast<std::size_t>(target) > source.data.size())
    return -1;
  source.offset = static_cast<std::size_t>(target);
  return target;
}

int64_t seekFixture(void *opaque, int64_t position, int whence) {
  auto *file = static_cast<std::FILE *>(opaque);
  if (whence & AVSEEK_SIZE) {
    const auto current = std::ftell(file);
    std::fseek(file, 0, SEEK_END);
    const auto size = std::ftell(file);
    std::fseek(file, current, SEEK_SET);
    return size;
  }
  if (std::fseek(file, static_cast<long>(position), whence & ~AVSEEK_FORCE))
    return -1;
  return std::ftell(file);
}
} // namespace

int main(int argc, char **argv) {
  AVFormatContext *format = nullptr;
  const bool memory = argc > 1 && std::strcmp(argv[1], "memory") == 0;
  const bool custom = memory ||
      (argc > 1 && std::strcmp(argv[1], "avio") == 0);
  std::FILE *file = nullptr;
  AVIOContext *io = nullptr;
  Bytes bytes;
  if (custom) {
    file = std::fopen("/fixture.webm", "rb");
    if (!file)
      return 2;
    if (memory) {
      std::fseek(file, 0, SEEK_END);
      const auto size = std::ftell(file);
      std::fseek(file, 0, SEEK_SET);
      bytes.data.resize(size);
      if (std::fread(bytes.data.data(), 1, size, file) !=
          static_cast<std::size_t>(size))
        return 4;
    }
    constexpr int bufferSize = 64 * 1024;
    auto *buffer = static_cast<unsigned char *>(av_malloc(bufferSize));
    io = avio_alloc_context(buffer, bufferSize, 0,
                            memory ? static_cast<void *>(&bytes) : file,
                            memory ? readMemory : readFixture, nullptr,
                            memory ? seekMemory : seekFixture);
    if (!io)
      return 3;
    format = avformat_alloc_context();
    format->pb = io;
    format->flags |= AVFMT_FLAG_CUSTOM_IO;
    format->interrupt_callback = {neverInterrupt, nullptr};
  }
  AVDictionary *options = nullptr;
  const int opened = avformat_open_input(
      &format, custom ? nullptr : "/fixture.webm", nullptr, &options);
  av_dict_free(&options);
  std::printf("FFMPEG_PROBE_OPEN %d\n", opened);
  if (opened < 0)
    return 1;
  const int info = avformat_find_stream_info(format, nullptr);
  std::printf("FFMPEG_PROBE_INFO %d streams=%u\n", info, format->nb_streams);
  avformat_close_input(&format);
  if (io) {
    av_freep(&io->buffer);
    avio_context_free(&io);
  }
  if (file) std::fclose(file);
  return info < 0 ? 1 : 0;
}
