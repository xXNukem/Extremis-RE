#include "extremis/resources/anm_format.h"

#include "extremis/resources/vga_palette.h"
#include "resource_io.h"

#include <vortex/core/graphics/indexed_palette.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace anm_format {
namespace {
constexpr std::size_t paletteBytes = 256 * 3;
constexpr std::size_t rows = 200;
constexpr std::size_t spanBytes = 4; // Two little-endian words per delta span.

unsigned word(const std::vector<std::uint8_t>& bytes, std::size_t at)
{
    return extremis::resources::littleEndian<2>(bytes, at, "Truncated ANM word");
}

class Lzss {
public:
    Lzss(const std::vector<std::uint8_t>& bytes,std::size_t start,std::size_t end)
        : bytes_(bytes),position_(start),end_(end) { dictionary_.fill(32); }
    std::uint8_t next()
    {
        if (remaining_ == 0) {
            if (nextIsLiteral()) return emit(read());
            const unsigned low = read();
            const unsigned high = read();
            source_ = low | ((high & 0xf0) << 4);
            remaining_ = (high & 0x0f) + 3;
        }

        // A match can read its own output. Advance the ring one byte at a time.
        const auto value = dictionary_[source_];
        source_ = (source_ + 1) & wrapMask;
        --remaining_;
        return emit(value);
    }

private:
    static constexpr unsigned wrapMask = 4095;

    bool nextIsLiteral()
    {
        if (mask_ == 0) {
            flags_ = read();
            mask_ = 0x80;
        }
        const bool literal = (flags_ & mask_) != 0;
        mask_ >>= 1;
        return literal;
    }

    std::uint8_t emit(std::uint8_t value)
    {
        dictionary_[write_] = value;
        write_ = (write_ + 1) & wrapMask;
        return value;
    }

    std::uint8_t read()
    {
        if (position_ >= end_) throw std::runtime_error("Truncated ANM LZSS stream");
        return bytes_[position_++];
    }
    const std::vector<std::uint8_t>& bytes_;
    std::size_t position_,end_;
    std::array<std::uint8_t, wrapMask + 1> dictionary_{};
    unsigned write_ = 4078, source_ = 0, remaining_ = 0;
    unsigned mask_ = 0, flags_ = 0;
};

// Each skip is relative to the end of the last run, even across row boundaries.
void applyDelta(std::vector<std::uint8_t>& frame, const std::vector<std::uint8_t>& bytes,
                std::size_t spans, Lzss& stream)
{
    std::size_t target = 0;
    for (std::size_t row = 0; row < rows; ++row) {
        const auto span = spans + row * spanBytes;
        target += word(bytes, span);
        const auto length = word(bytes, span + 2);
        if (target + length > frame.size()) throw std::runtime_error("ANM delta exceeds framebuffer");
        for (unsigned p = 0; p < length; ++p) frame[target++] = stream.next();
    }
}

Animation decodePages(const std::vector<std::uint8_t>& bytes, std::size_t paletteAt, unsigned count)
{
    Animation result;
    const auto palette = vga_palette::decode(bytes.data() + paletteAt, "Invalid ANM VGA palette");
    result.palette=vortex::palette::pack(palette);
    result.palette[0]=255; // Player 0x1477b forces the first palette entry black.
    result.frames.reserve(count);
    std::size_t offset = paletteAt + paletteBytes;
    std::vector<std::uint8_t> frame(320 * rows, 0);
    for (unsigned index = 0; index < count; ++index) {
        const auto size = word(bytes, offset);
        offset += 2;
        const auto tableBytes = index && size ? rows * spanBytes : 0;
        if (tableBytes + size > bytes.size() - offset) throw std::runtime_error("Truncated ANM frame");
        const auto start = offset + tableBytes;
        Lzss stream(bytes, start, start + size);
        if (index == 0) {
            if (!size) throw std::runtime_error("Missing initial ANM frame");
            for (auto& pixel : frame) pixel = stream.next();
        } else if (size) {
            applyDelta(frame, bytes, offset, stream);
        }
        offset = start + size;
        result.frames.push_back(frame);
    }
    if(offset!=bytes.size()) throw std::runtime_error("Unexpected trailing ANM data");
    return result;
}

std::vector<std::uint8_t> readPages(const std::filesystem::path& path, const char* openError)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error(openError + path.string());
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
} // namespace

Animation decode(const std::vector<std::uint8_t>& bytes)
{
    if(bytes.size() < 6 + paletteBytes || bytes[0]!='A' || bytes[1]!='N' || bytes[2]!='M' || bytes[3]!='1')
        throw std::runtime_error("Invalid ANM1 header");
    const unsigned count=word(bytes,4);
    if(!count || count>1000) throw std::runtime_error("Invalid ANM frame count");
    return decodePages(bytes, 6, count);
}

Animation load(const std::filesystem::path& path)
{
    return decode(readPages(path, "Cannot open ANM: "));
}

Animation decodeVga(const std::vector<std::uint8_t>& bytes)
{
    if (bytes.size() < 4 + paletteBytes || bytes[0]!='V' || bytes[1]!='G' || bytes[2]!='A' || bytes[3]!='1')
        throw std::runtime_error("Invalid VGA1 header");
    // 0x146f9 enters 0x14b5e with the length-prefixed stream at +772.
    return decodePages(bytes, 4, 1);
}

Animation loadVga(const std::filesystem::path& path)
{
    return decodeVga(readPages(path, "Cannot open VGA: "));
}
} // namespace anm_format
