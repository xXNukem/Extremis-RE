#include "app/startup/user_settings.h"

#include <vortex/platform/sdl_presentation.h>
#include <SDL3/SDL.h>

#include <charconv>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

std::filesystem::path userSettingsPath()
{
    const std::unique_ptr<char, decltype(&SDL_free)> directory(
        SDL_GetPrefPath("Extremis RE", "Extremis RE"), SDL_free);
    if (!directory) {
        SDL_Log("Configuration directory unavailable: %s", SDL_GetError());
        return {};
    }
    return std::filesystem::u8path(directory.get()) / "settings.ini";
}

namespace {
void applySetting(UserSettings& settings, std::string_view key, unsigned value)
{
    auto& video = settings.render.preferences;
    if (key == "aspect" && value <= 3) {
        video.aspectChoice = value;
    } else if (key == "fov") {
        if (value >= VideoPreferences::minFov && value <= VideoPreferences::maxFov &&
            value % VideoPreferences::fovStep == 0)
            video.fovDegrees = value;
    } else if (key == "render_backend" && value <= unsigned(platform::sdl::RenderBackend::GPU)) {
        settings.backend = static_cast<platform::sdl::RenderBackend>(value);
    } else if (key == "resolution" && value <= maxDosResolutionScale) {
        auto& mode = settings.render.mode;
        mode.nativeMax = value == 0;
        mode.renderScale = mode.nativeMax ? 1 : static_cast<int>(value);
    } else if (key == "master_volume" && value <= 100) {
        settings.masterVolume = value;
    } else if (key == "language" && value <= unsigned(UserLanguage::Spanish)) {
        settings.language = static_cast<UserLanguage>(value);
    } else if (value <= 1) {
        const bool enabled = value != 0;
        if (key == "fisheye") video.fisheyeEnabled = enabled;
        else if (key == "floor_and_ceiling") video.floorAndCeiling = enabled;
        else if (key == "enhanced_gore") video.enhancedGore = enabled;
        else if (key == "vsync") settings.vsync = enabled;
        else if (key == "classic_controls") settings.classicControls = enabled;
        else if (key == "ignore_locker_codes") settings.ignoreLockerCodes = enabled;
        else if (key == "enable_multiple_weapon_slots") settings.enableMultipleWeaponSlots = enabled;
        else if (key == "enhanced_map") settings.enhancedMap = enabled;
        else if (key == "simplified_names") settings.simplifiedNames = enabled;
    }
}
} // namespace

UserSettings loadUserSettings(const std::filesystem::path& path,
                              const std::filesystem::path& originalConfig)
{
    UserSettings settings;
    // Preserve the port's first-run floor/ceiling default from the DOS resources.
    if (!originalConfig.empty()) {
        std::ifstream original(originalConfig, std::ios::binary | std::ios::ate);
        if (original && original.tellg() == 13) {
            char value = 0;
            original.seekg(12);
            if (original.get(value)) settings.render.preferences.floorAndCeiling = value != 0;
        }
    }
    if (path.empty()) return settings;

    std::ifstream input(path, std::ios::binary);
    bool hasLighting = false;
    for (std::string line; std::getline(input, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto separator = line.find('=');
        if (separator == std::string::npos) continue;
        const std::string_view key(line.data(), separator);
        const auto* begin = line.data() + separator + 1;
        const auto* end = line.data() + line.size();
        unsigned value = 0;
        const auto parsed = std::from_chars(begin, end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end) continue;

        if (key == "lighting" && value <= unsigned(LightingMode::Vortex)) {
            settings.render.preferences.lighting = static_cast<LightingMode>(value);
            hasLighting = true;
        } else if (key == "colored_lights" && value <= 1 && !hasLighting) {
            settings.render.preferences.lighting = value ? LightingMode::Original : LightingMode::Off;
        } else {
            applySetting(settings, key, value);
        }
    }
    return settings;
}

bool saveUserSettings(const std::filesystem::path& path, const UserSettings& settings)
{
    if (path.empty()) return false;
    auto temporary = path;
#ifdef _WIN32
    const auto process = _getpid();
#else
    const auto process = getpid();
#endif
    temporary += ".tmp." + std::to_string(process);
    const auto& video = settings.render.preferences;
    const auto& mode = settings.render.mode;
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    output << "aspect=" << video.aspectChoice << '\n'
           << "fov=" << video.fovDegrees << '\n'
           << "render_backend=" << unsigned(settings.backend) << '\n'
           << "resolution=" << (mode.nativeMax ? 0 : mode.renderScale) << '\n'
           << "fisheye=" << video.fisheyeEnabled << '\n'
           << "floor_and_ceiling=" << video.floorAndCeiling << '\n'
           << "lighting=" << unsigned(video.lighting) << '\n'
           << "enhanced_gore=" << video.enhancedGore << '\n'
           << "vsync=" << settings.vsync << '\n'
           << "master_volume=" << settings.masterVolume << '\n'
           << "classic_controls=" << settings.classicControls << '\n'
           << "ignore_locker_codes=" << settings.ignoreLockerCodes << '\n'
           << "enable_multiple_weapon_slots=" << settings.enableMultipleWeaponSlots << '\n'
           << "enhanced_map=" << settings.enhancedMap << '\n'
           << "simplified_names=" << settings.simplifiedNames << '\n'
           << "language=" << unsigned(settings.language) << '\n';
    output.close();
    std::error_code error;
    if (output) {
        std::filesystem::rename(temporary, path, error);
        if (!error) return true;
    }
    SDL_Log("Could not save user settings: %s", error ? error.message().c_str() : "write failed");
    std::filesystem::remove(temporary, error);
    return false;
}

bool applyPreferredVSync(SDL_Renderer* renderer, const UserSettings& settings)
{
    const int interval=settings.vsync ? 1 : SDL_RENDERER_VSYNC_DISABLED;
    if (vortex::presentation::changeSync(renderer,interval).accepted()) return true;
    SDL_Log("VIDEO: could not apply the VSync preference: %s", SDL_GetError());
    return false;
}
