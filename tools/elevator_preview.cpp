#include "extremis/audio/game_audio.h"
#include "extremis/cinematics/original_elevator.h"
#include "extremis/cinematics/original_elevator_player.h"
#include "../src/platform/sdl/diagnostic_session.h"

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>

#include <exception>
#include <iostream>
#include <string>
#include <string_view>

namespace {
constexpr int floorDeltas[]{1, 3, -1, -3};

int checkElevator(const original_elevator::Resources& resources)
{
    using original_elevator::Phase;
    for (int delta : floorDeltas) {
        original_elevator::Presentation preview(resources, delta);
        unsigned retraces = 0;
        while (preview.phase() != Phase::Done && retraces < 2000) {
            preview.step();
            ++retraces;
        }
        if (preview.phase() != Phase::Done) return 1;
        std::cout << "delta " << delta << ": " << retraces << " retraces, last q=" << preview.q() << '\n';
    }
    return 0;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2 || argc > 3 || (argc == 3 && std::string_view(argv[2]) != "--check")) {
        std::cerr << "Usage: " << argv[0] << " path/to/DATA [--check]\n";
        return 2;
    }
    try {
        // Validate all graphics before creating a window or playing anything.
        const auto resources = original_elevator::loadResources(argv[1]);
        if (argc == 3) return checkElevator(resources);

        const platform::sdl::diagnostics::SdlSession video(SDL_INIT_VIDEO);
        vortex::presentation::Display display;
        platform::sdl::diagnostics::checkSdl(display.open({"Extremis elevator preview", 960, 720}));
        const auto [window, renderer] = display.handles();
        GameAudio audio;
        audio.load(argv[1]);
        for (int delta : floorDeltas) {
            const auto title = std::string("Ascensor: ") + (delta > 0 ? "subir " : "bajar ") +
                (delta == 1 || delta == -1 ? "un piso" : "varios pisos");
            SDL_SetWindowTitle(window, title.c_str());
            std::cout << title << std::endl;
            const auto result = showOriginalElevator(window, renderer, argv[1], delta, audio);
            if (result != StartupCreditsResult::Continue) return result == StartupCreditsResult::Error ? 1 : 0;
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
