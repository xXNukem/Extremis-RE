#pragma once
#include <array>
#include <cstddef>
#include <istream>
#include <stdexcept>
#include <string>

namespace extremis::resources {
inline std::string readTerminatedText(std::istream& source,std::size_t maximum) {
    std::string text;
    for (;;) {
        const int c=source.get();
        if (c==0) return text;
        if (c==std::istream::traits_type::eof() || text.size()==maximum)
            throw std::runtime_error("Missing or invalid executable text");
        text.push_back(char(c));
    }
}
inline std::string readFixedText(std::istream& source,unsigned offset,unsigned length) {
    source.seekg(offset);
    auto text=readTerminatedText(source,length);
    if (text.size()!=length) throw std::runtime_error("Unexpected executable text length");
    return text;
}

// Installation checks and playback read the same fields, in file order within each scene.
inline std::array<std::string, 2> readIntroText(std::istream& source)
{
    return {readFixedText(source, 0x23906, 350), readFixedText(source, 0x23a68, 316)};
}

inline std::array<std::string, 4> readShuttleText(std::istream& source)
{
    return {readFixedText(source, 0x22e2c, 178), readFixedText(source, 0x22edf, 197),
            readFixedText(source, 0x22fa5, 197), readFixedText(source, 0x2306b, 214)};
}
} // namespace extremis::resources
