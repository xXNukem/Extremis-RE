#include "extremis/cinematics/original_shuttle.h"
#include "extremis/cinematics/original_shuttle_player.h"
#include "extremis/resources/audio_data.h"
#include "../src/platform/sdl/diagnostic_session.h"

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>

#include <exception>
#include <filesystem>
#include <iostream>
#include <string_view>

namespace {
int checkShuttle(const std::filesystem::path& directory)
{
    using original_shuttle::Scene;
    original_shuttle::Presentation preview(original_shuttle::loadResources(directory));
    for (unsigned i = 0; i < static_cast<unsigned>(Scene::Done); ++i) {
        const auto& stage = original_shuttle::stage(static_cast<Scene>(i));
        const auto sample = audio::loadSample(directory / stage.sound);
        if (sample.rate != 5000 || sample.pcm.empty()) return 1;
    }
    auto last = Scene::Done;
    unsigned steps = 0;
    while (preview.scene() != Scene::Done && ++steps < 20000) {
        if (preview.scene() != last) {
            last = preview.scene();
            std::cout << static_cast<int>(last) << ": " << original_shuttle::stage(last).visual << '\n';
        }
        preview.step(3, true, true);
    }
    return preview.scene() == Scene::Done ? 0 : 1;
}
} // namespace

int main(int argc, char** argv)
{
    const std::string_view option = argc == 3 ? argv[2] : "";
    if (argc < 2 || argc > 3 || (argc == 3 && option != "--check" && option != "--inherited-escape")) {
        std::cerr << "Usage: " << argv[0] << " path/to/DATA [--check|--inherited-escape]\n";
        return 2;
    }
    try {
        if (option == "--check") return checkShuttle(argv[1]);

        const platform::sdl::diagnostics::SdlSession video(SDL_INIT_VIDEO);
        vortex::presentation::Display display;
        platform::sdl::diagnostics::checkSdl(display.open({"Extremis shuttle: level 22 to 23", 960, 720}));
        const auto result = showOriginalShuttle(display.window(), display.renderer(), argv[1],
                                                option == "--inherited-escape");
        return result == StartupCreditsResult::Error ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
