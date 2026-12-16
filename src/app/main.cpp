#include "session/app_session.h"
#include "startup/original_data.h"
#include "startup/startup_sequence.h"
#include "app/startup/port_menu.h"
#include "extremis/ui/localization.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <vortex/platform/sdl_presentation.h>

#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace {
void openDiagnosticLog(std::ofstream& log)
{
    if (!SDL_getenv("EXTREMIS_ENEMY_TRACE") && !SDL_getenv("EXTREMIS_SURGE_TRACE")) return;
    const std::unique_ptr<char, decltype(&SDL_free)> directory(
        SDL_GetPrefPath("Extremis RE", "Extremis RE"), SDL_free);
    if (!directory) return;

    const auto path = std::filesystem::u8path(directory.get()) / "extremis-diagnostics.log";
    log.open(path, std::ios::trunc);
    if (!log) return;
    SDL_SetLogOutputFunction([](void* context, int, SDL_LogPriority, const char* message) {
        auto& output = *static_cast<std::ofstream*>(context);
        output << SDL_GetTicksNS() << ' ' << message << '\n';
        output.flush();
    }, &log);
    SDL_Log("Diagnostics file: %s", path.u8string().c_str());
}

int run(app::LaunchOptions options)
{
    const auto* base=SDL_GetBasePath();
    const auto executableDirectory=base ? std::filesystem::u8path(base) : std::filesystem::path{};
    std::string detectedPath;
    if (!options.labPath && !executableDirectory.empty()) {
        SDL_Log("Original data search base: %s",executableDirectory.u8string().c_str());
        const auto found=app::findOriginalData(executableDirectory);
        if (!found.empty()) {
            detectedPath=found.u8string();
            options.labPath=detectedPath.c_str();
        }
    }
    std::string dataError;
    if (!options.labPath || !app::validateOriginalData(std::filesystem::u8path(options.labPath),dataError)) {
        const std::string message=options.labPath
            ? "The original In Extremis installation at:\n" + std::string(options.labPath) +
              "\nis invalid:\n" + dataError
            : "Extremis RE requires the original In Extremis files.\n"
              "Place GAME.LAB and EXTREMIS.EXE beside the executable or in a subfolder, "
              "with their original DATA folder beside GAME.LAB.\n"
              "For a macOS .app, the same layout is accepted beside the .app.";
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Extremis RE: original data required",
                                 message.c_str(),nullptr);
        SDL_Log("%s",message.c_str());
        return 1;
    }

    app::AppSession session(options.vitalsDebug);
    if (!session.loadInitialLevel(options)) return 1;

    const auto labDirectory = std::filesystem::u8path(options.labPath).parent_path();
    const auto settingsPath = options.trial?options.trial->directory/"settings.cfg":userSettingsPath();
    auto settings = loadUserSettings(settingsPath, labDirectory / "EXTREMIS.CFG");
    const localization::ScopedLanguage languageScope(settings.language);
    vortex::presentation::Display display;
    if (!display.open({session.windowTitle().c_str(),960,600,
                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (options.trial?0:SDL_WINDOW_FULLSCREEN)},
                      [&](SDL_Window* window){return createPortRenderer(window,settings);})) {
        SDL_Log("Display creation failed: %s", SDL_GetError());
        return 1;
    }
    auto [window,renderer]=display.handles();
    const auto savedMode=settings.render.mode;
    if (!options.trial) initializePortVideo(window,renderer,settings);
    if (savedMode.nativeMax!=settings.render.mode.nativeMax ||
        savedMode.renderScale!=settings.render.mode.renderScale)
        saveUserSettings(settingsPath,settings);

    int exitCode = 0;
    const auto dataDirectory = labDirectory / "DATA";
    const continuation::Checkpoint* checkpoint=nullptr;
    const auto credits=options.trial?StartupCreditsResult::SkipAll:app::playStartupSequence(window,renderer,options,dataDirectory,
                                                session.hasLevel(),settings,settingsPath,exitCode,checkpoint);
    if (credits==StartupCreditsResult::Continue || credits==StartupCreditsResult::SkipAll)
        session.run(window,renderer,options,dataDirectory,settings,settingsPath,exitCode,checkpoint);

    return exitCode;
}
} // namespace

int main(int argc, char* argv[])
{
    std::optional<vortex::world::TrialSession> trial;
    std::string lab;
    std::optional<app::LaunchOptions> options;
    if (argc==3 && std::string(argv[1])=="--vortex-play") {
        try {
            trial.emplace(std::filesystem::u8path(argv[2]));
            lab=trial->input.resources.u8string();
            options.emplace(app::LaunchOptions{lab.c_str(),false,false,false,false,&*trial});
        } catch (const std::exception& e) { SDL_Log("%s",e.what()); return 1; }
    } else options=app::parseLaunchOptions(argc, argv);
    if (!options) return 1;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL initialization failed: %s", SDL_GetError());
        return 1;
    }

    SDL_LogOutputFunction previous = nullptr;
    void* previousContext = nullptr;
    SDL_GetLogOutputFunction(&previous, &previousContext);
    std::ofstream diagnosticLog;
    int exitCode = 1;
    try {
        if (!trial) openDiagnosticLog(diagnosticLog);
        exitCode = run(*options);
    } catch (const std::exception& error) {
        if (trial) trial->report(error.what());
        SDL_Log("Application failed: %s", error.what());
    }
    if (diagnosticLog.is_open()) SDL_SetLogOutputFunction(previous, previousContext);
    SDL_Quit();
    return exitCode;
}
