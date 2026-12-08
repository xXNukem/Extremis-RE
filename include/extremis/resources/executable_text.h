#pragma once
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
}
