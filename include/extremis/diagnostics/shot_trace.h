#pragma once

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace extremis::shot_trace {
inline const char* const mode = std::getenv("EXTREMIS_SHOT_TRACE");
inline const bool pixels = mode && mode[0]=='p';
inline thread_local unsigned long long frame = 0;

#if defined(__clang__) || defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
inline void event(const char* kind, const char* format, ...)
{
    if (!mode) return;
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    std::fprintf(stderr, "SHOT %lld %llu %s ", static_cast<long long>(ns), frame, kind);
    std::va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
    std::fputc('\n', stderr);
}
}
