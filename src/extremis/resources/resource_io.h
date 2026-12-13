#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <stdexcept>
#include <string>
#include <vector>

namespace extremis::resources {
// Fields in the original byte streams are unaligned and little-endian.
template<unsigned Width>
std::uint32_t littleEndian(const std::vector<std::uint8_t>& bytes, std::size_t offset,
                           const char* truncated)
{
    static_assert(Width == 1 || Width == 2 || Width == 4);
    if (offset > bytes.size() || Width > bytes.size() - offset)
        throw std::runtime_error(truncated);

    std::uint32_t result = 0;
    for (unsigned i = 0; i < Width; ++i)
        result |= std::uint32_t(bytes[offset + i]) << (8 * i);
    return result;
}

// The format reader has checked the size and left the stream at the end.
inline std::vector<std::uint8_t> readContents(std::ifstream& file, std::size_t size,
                                               const std::filesystem::path& path,
                                               const char* readError = nullptr)
{
    std::vector<std::uint8_t> bytes(size);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
        if (readError) throw std::runtime_error(readError);
        throw std::runtime_error("Cannot read " + path.string());
    }
    return bytes;
}

inline std::vector<std::uint8_t> readBoundedFile(const std::filesystem::path& path,
                                                 std::streamoff minimum, std::streamoff maximum,
                                                 const char* invalidFile, const char* readError = nullptr)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (!file || size < minimum || size > maximum)
        throw std::runtime_error(invalidFile + path.string());
    return readContents(file, static_cast<std::size_t>(size), path, readError);
}
} // namespace extremis::resources
