#pragma once

#include "test_check.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace extremis_test {
using Bytes = std::vector<std::uint8_t>;

inline void writeFixture(const std::filesystem::path& path, const Bytes& bytes,
                         const char* message = "Cannot write fixture")
{
    std::ofstream file(path, std::ios::binary);
    if (!bytes.empty()) {
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    file.close();
    check(bool(file), message);
}

// Encode synthetic input independently of the resource readers.
inline void put16(Bytes& bytes, std::size_t at, std::uint16_t value)
{
    bytes.at(at) = value & 0xff;
    bytes.at(at + 1) = value >> 8;
}

inline void put32(Bytes& bytes, std::size_t at, std::uint32_t value)
{
    put16(bytes, at, value & 0xffff);
    put16(bytes, at + 2, value >> 16);
}

// Row-major fixture data, independent of production clipping and blitting.
// The caller checks the rectangle and uses at() against the actual pixel count.
inline std::size_t pixelOffset(int width, int x, int y)
{
    check(x >= 0 && x < width && y >= 0, "Invalid reference pixel");
    const auto pitch = std::size_t(width);
    const auto column = std::size_t(x);
    check(std::size_t(y) <= (std::numeric_limits<std::size_t>::max() - column) / pitch,
          "Reference pixel offset too large");
    return std::size_t(y) * pitch + column;
}

inline Bytes spriteDirectory(std::size_t count)
{
    check(count <= std::numeric_limits<std::uint16_t>::max(), "Too many test sprites");
    Bytes bytes(4 + 4 * count);
    put16(bytes, 2, static_cast<std::uint16_t>(count));
    return bytes;
}

inline void recordSpriteOffset(Bytes& bytes, std::size_t image)
{
    // SPR offsets are relative to the start of the directory, after the four-byte header.
    const std::size_t offset = bytes.size() - 4;
    check(offset <= std::numeric_limits<std::uint32_t>::max(), "Test SPR offset too large");
    put32(bytes, 4 + 4 * image, static_cast<std::uint32_t>(offset));
}

inline void writeMonsterBank(const std::filesystem::path& directory, unsigned bank, unsigned frames,
                             const char* message = "Cannot write fixture")
{
    std::filesystem::create_directories(directory);
    const auto name = "MONS" + std::to_string(bank);
    auto bytes = spriteDirectory(frames);
    for (unsigned i = 0; i < frames; ++i) {
        recordSpriteOffset(bytes, i);
        bytes.insert(bytes.end(), {2, 0, 2, 0, 1, 0, 2, 0, 0, 1, 1, 1});
    }
    writeFixture(directory / (name + ".SPR"), bytes, message);
    writeFixture(directory / "PAL1.PAL", Bytes(768, 63), message);
    writeFixture(directory / (name + ".SPT"), Bytes(frames * 8, 0), message);
}
} // namespace extremis_test
