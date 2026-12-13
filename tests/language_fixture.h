#pragma once

#include "test_check.h"
#include "extremis/ui/localization.h"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace extremis_test {
// The active scope borrows the setting. Changing it must be visible to
// existing renderers without rebuilding them or rebinding the scope.
inline void selectLanguage(localization::Language& setting, localization::Language requested)
{
    setting = requested;
    check(localization::current() == requested, "Active language did not follow the setting");
}

template<class Renderer, class State>
auto drawTranslations(const Renderer& renderer, const State& state, localization::Language& setting,
                      const char* drawFailure, const char* comparisonFailure)
{
    using localization::Language;
    const auto draw = [&](Language language, const char* name) {
        selectLanguage(setting, language);
        std::vector<std::uint32_t> pixels(320 * 200);
        if (!renderer.draw(pixels, state)) throw std::runtime_error(std::string(name) + drawFailure);
        return pixels;
    };

    std::array pages{draw(Language::English, "English "), draw(Language::Spanish, "Spanish "),
                     draw(Language::French, "French ")};
    const auto& [english, spanish, french] = pages;
    check(english != spanish && english != french && spanish != french, comparisonFailure);
    return pages;
}
} // namespace extremis_test
