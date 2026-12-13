#include "launch_options.h"

#include <iostream>
#include <optional>
#ifdef EXTREMIS_DEBUG_MENU
#include <string_view>
#endif

namespace app {
std::optional<LaunchOptions> parseLaunchOptions(int argc, char* argv[])
{
    LaunchOptions options{};
    if (argc >= 2) options.labPath = argv[1];
    if (argc < 3) return options;

#ifdef EXTREMIS_DEBUG_MENU
    if (argc == 3) {
        const std::string_view mode(argv[2]);
        options.communicationDebug = mode == "--communication-debug";
        options.shuttleDebug = mode == "--shuttle-debug";
        options.vitalsDebug = mode == "--vitals-debug";
        options.destructionDebug = mode == "--self-destruction-debug";
        if (options.communicationDebug || options.shuttleDebug || options.vitalsDebug || options.destructionDebug)
            return options;
    }
#endif
    std::cerr << "Usage: " << argv[0] << " [path/to/GAME.LAB"
#ifdef EXTREMIS_DEBUG_MENU
              << " [--vitals-debug|--self-destruction-debug|--shuttle-debug|--communication-debug]"
#endif
              << "]\n";
    return std::nullopt;
}
}
