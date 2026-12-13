#pragma once

#include <stdexcept>

namespace extremis_test {
inline void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class Error = std::runtime_error, class Action>
void expectRejection(Action attempt, const char* message)
{
    try {
        attempt();
    } catch (const Error&) {
        return;
    }
    throw std::runtime_error(message);
}
} // namespace extremis_test
