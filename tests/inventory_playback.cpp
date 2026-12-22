#include "session/app_session.h"
#include "app/startup/port_menu.h"
#include "app/startup/user_settings.h"
#include "extremis/gameplay/player/continuation.h"
#include "extremis/render/first_person/presentation/video_render_settings.h"
#include "extremis/ui/localization.h"
#include "platform/sdl/video/backend_renderer.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <vortex/platform/sdl_presentation.h>

#include <array>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace {
int run(const char* lab, int profile, int width, int height, bool bomb)
{
    app::LaunchOptions options{};
    options.labPath = lab;
    app::AppSession session(false);
    if (!session.loadInitialLevel(options)) return 1;
    UserSettings settings{};
    using Language = UserLanguage;
    const int preset = bomb ? profile % 4 : profile;
    constexpr std::array languages{Language::Spanish, Language::Spanish, Language::French,
                                   Language::English, Language::French,  Language::English};
    settings.ignoreLockerCodes = preset < 4;
    settings.language = languages.at(preset);
    settings.simplifiedNames = preset == 1 || preset == 3 || preset == 4;
    settings.classicControls = preset == 2;
    settings.enableMultipleWeaponSlots = preset == 3;
    settings.masterVolume = 0;
    auto& video = settings.render.preferences;
    video.aspectChoice = preset >= 4 ? unsigned(5 - preset) : unsigned(preset);
    video.fisheyeEnabled = preset == 1 || preset == 2;
    video.floorAndCeiling = preset != 2;
    video.lighting = preset == 2   ? LightingMode::Off
                     : preset == 1 ? LightingMode::Vortex
                                    : LightingMode::Original;
    video.enhancedGore = preset == 1;
    video.fovDegrees = preset == 2 ? 120 : preset == 3 ? 60 : 70;
    settings.render.mode.renderScale = preset == 2 ? 1 : 2;
    if (bomb) {
        constexpr std::array bombLanguages{Language::Spanish, Language::English, Language::French};
        constexpr std::array lighting{LightingMode::Original, LightingMode::Off, LightingMode::Vortex};
        settings.language = bombLanguages.at((profile / 4) % 3);
        video.lighting = lighting.at(profile / 12);
    }
    const localization::ScopedLanguage language(settings.language);
    vortex::presentation::Display display;
    if (!display.open({"Inventory playback", width, height, SDL_WINDOW_HIDDEN},
                      [&](SDL_Window* window) { return createPortRenderer(window, settings); }))
        throw std::runtime_error(SDL_GetError());
    auto [window, renderer] = display.handles();
    const auto* api = platform::sdl::activeGpuApi(renderer);
    SDL_Log("Playback renderer=%s API=%s profile=%d size=%dx%d", SDL_GetRendererName(renderer),
            api ? api : "CPU", profile, width, height);
    const auto* checkpoint = continuation::find("CARTOON0");
    if (!checkpoint) throw std::runtime_error("Missing checkpoint");
    int result = 0;
    const auto data = std::filesystem::u8path(lab).parent_path() / "DATA";
    session.run(window, renderer, options, data, settings, "playback.ini", result, checkpoint);
    return result;
}
}

int main(int argc, char** argv)
{
    if ((argc != 5 && argc != 6) || !SDL_Init(SDL_INIT_VIDEO)) return 1;
    int result = 1;
    try {
        result = run(argv[1], std::stoi(argv[2]), std::stoi(argv[3]), std::stoi(argv[4]), argc == 6);
    } catch (const std::exception& e) {
        SDL_Log("Inventory playback failed: %s", e.what());
    }
    SDL_Quit();
    return result;
}
