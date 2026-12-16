#pragma once

#include <optional>
#include <vortex/world/trial.h>

namespace app {
struct LaunchOptions {
    const char* labPath;
    bool communicationDebug;
    bool shuttleDebug;
    bool vitalsDebug;
    bool destructionDebug;
    const vortex::world::TrialSession* trial=nullptr;
};

std::optional<LaunchOptions> parseLaunchOptions(int argc, char* argv[]);
}
