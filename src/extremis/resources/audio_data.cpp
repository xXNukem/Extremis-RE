#include "extremis/resources/audio_data.h"

#include "resource_io.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace audio {
namespace {
using extremis::resources::littleEndian;
constexpr auto truncated = "Truncated DSS field";
constexpr std::size_t headerBytes = 44;

std::size_t sampleSize(const std::vector<std::uint8_t>& bytes, std::size_t start)
{
    if (start > bytes.size() || bytes.size() - start < headerBytes)
        throw std::runtime_error("Truncated DSS header");
    const auto count = littleEndian<4>(bytes, start + 30, truncated);
    if (count == 0 || count > bytes.size() - start - headerBytes)
        throw std::runtime_error("Invalid DSS sample length");
    return headerBytes + count;
}

Sample sampleAt(const std::vector<std::uint8_t>& bytes, std::size_t start, std::size_t size)
{
    if (std::string(bytes.begin()+start,bytes.begin()+start+4) != "DSS1")
        throw std::runtime_error("Unsupported DSS signature");
    Sample sample;
    sample.name.assign(bytes.begin()+start+4,bytes.begin()+start+28);
    while (!sample.name.empty() && (sample.name.back() == ' ' || sample.name.back() == '\0'))
        sample.name.pop_back();
    sample.rate = littleEndian<2>(bytes, start + 28, truncated);
    if (sample.rate != 5000) throw std::runtime_error("Unvalidated DSS sample rate (expected 5000)");
    sample.loopFlag = static_cast<std::uint16_t>(littleEndian<2>(bytes, start + 34, truncated));
    sample.loopBegin = littleEndian<4>(bytes, start + 36, truncated);
    sample.loopEnd = littleEndian<4>(bytes, start + 40, truncated);
    if (sample.loopFlag && (sample.loopBegin >= sample.loopEnd || sample.loopEnd > size - headerBytes))
        throw std::runtime_error("Invalid DSS loop bounds");
    sample.pcm.reserve(size - headerBytes);
    for (auto p = start + headerBytes; p < start+size; ++p)
        sample.pcm.push_back((int(bytes[p])-128)/128.0f);
    return sample;
}

std::vector<std::uint8_t> read(const std::filesystem::path& path)
{
    return extremis::resources::readBoundedFile(path, 0, 128 * 1024 * 1024,
                                                "Cannot read DSS or unsupported size: ");
}
} // namespace

Sample decodeSample(const std::vector<std::uint8_t>& bytes)
{
    if (sampleSize(bytes,0) != bytes.size()) throw std::runtime_error("Trailing DSS data");
    return sampleAt(bytes, 0, bytes.size());
}

Bank decodeBank(const std::vector<std::uint8_t>& bytes)
{
    const auto count = littleEndian<2>(bytes, 0, truncated);
    constexpr auto minimumEffectBytes = 3 + headerBytes + 1;
    if (count == 0 || count > bytes.size() / minimumEffectBytes) throw std::runtime_error("Invalid DSS bank count");
    Bank bank;
    bank.reserve(count);
    std::size_t p = 2;
    for (unsigned i = 0; i < count; ++i) {
        const auto volume = littleEndian<1>(bytes, p, truncated);
        const auto continuous = littleEndian<1>(bytes, p + 1, truncated);
        const auto priority = littleEndian<1>(bytes, p + 2, truncated);
        if (volume > 64 || (continuous != 0 && continuous != 255))
            throw std::runtime_error("Unsupported DSS bank metadata");
        p += 3;
        const auto size = sampleSize(bytes,p);
        bank.push_back({sampleAt(bytes, p, size),std::uint8_t(volume),std::uint8_t(continuous),
                        std::uint8_t(priority)});
        p += size;
    }
    if (p != bytes.size()) throw std::runtime_error("DSS bank count/length mismatch");
    return bank;
}

Sample loadSample(const std::filesystem::path& path) { return decodeSample(read(path)); }
Bank loadBank(const std::filesystem::path& path) { return decodeBank(read(path)); }
} // namespace audio
