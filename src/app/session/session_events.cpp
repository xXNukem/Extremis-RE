#include "app_session.h"

#include "../startup/startup_sequence.h"
#include "app/session/victory_session.h"
#include "app/startup/port_menu.h"
#include "extremis/audio/game_audio.h"
#include "extremis/cinematics/player_death.h"
#include "extremis/diagnostics/shot_trace.h"
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/world/door_control.h"
#include "platform/sdl/input/player_input.h"
#include "platform/sdl/input/survival_input.h"
#ifdef EXTREMIS_DEBUG_MENU
#include "app/diagnostics/debug_menu.h"
#include "platform/sdl/video/frame_profiler.h"
#include <cstddef>
#include <cstdint>
#endif

#include <SDL3/SDL.h>
#include <vortex/input/sdl_input.h>

#include <filesystem>
#include <optional>

namespace app {
namespace {
std::optional<unsigned> slotForKey(SDL_Scancode key)
{
    if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_6) return unsigned(key - SDL_SCANCODE_1);
    if (key >= SDL_SCANCODE_KP_1 && key <= SDL_SCANCODE_KP_6) return unsigned(key - SDL_SCANCODE_KP_1);
    return std::nullopt;
}
} // namespace

AppSession::EventBatch AppSession::pollEvents(SDL_Window*& window, SDL_Renderer*& renderer, std::optional<FirstPersonRenderer>& view,
    [[maybe_unused]] const LaunchOptions& options, const std::filesystem::path& dataDirectory,
    UserSettings& settings, const std::filesystem::path& settingsPath, int& exitCode, vortex::ActiveClock& sessionTime,
    PlayerInput& playerInput, GameAudio& gameAudio, const DoorControl& doorControl,
    player::DeathPresentation* deathPresentation,
    const VictorySession& victory, bool show3D, EventBatch result
#ifdef EXTREMIS_DEBUG_MENU
    , DebugMenu& debugMenu, platform::sdl::video_profiling::FrameProfiler& profiler,
    vortex::PresentRate& fps
#endif
)
{
    const auto windowId=SDL_GetWindowID(window);
    const auto status=vortex::input::pollWindow(windowId,[&](const SDL_Event& event) {
        const bool keyboard = event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP;
        const bool foreignKey = keyboard && event.key.windowID != windowId;
        const bool pressed = event.type == SDL_EVENT_KEY_DOWN && !foreignKey && !event.key.repeat;
        if (event.type==SDL_EVENT_RENDER_DEVICE_RESET &&
            event.render.windowID==windowId)
            applyPreferredVSync(renderer,settings);
        if (extremis::shot_trace::mode &&
            (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_UP) &&
            event.button.button==SDL_BUTTON_LEFT && event.button.windowID==windowId) {
            const auto now=SDL_GetTicksNS();
            const auto age=event.button.timestamp && event.button.timestamp<=now ?
                static_cast<double>(now-event.button.timestamp)*1e-6 : -1.;
            extremis::shot_trace::event("input", "down=%d queue_ms=%.3f",
                event.type==SDL_EVENT_MOUSE_BUTTON_DOWN,age);
        }
        if(deathPresentation && deathPresentation->active()) {
            if(vortex::input::closeRequested(event,windowId,true)) result.running=false;
            if (pressed) {
                result.deathKey=true;
                // Keep the opt-in diagnostic reset available during death.
                if(event.key.scancode==SDL_SCANCODE_F10 && !victory.processed())
                    survival.handleInput(platform::sdl::survivalInput(event, windowId));
            }
            playerInput.handleEvent(event,false);
            return true;
        }
        // The zone keypad owns Escape while it is on screen.
        const bool classicGameplay=settings.classicControls && show3D && survival.alive() &&
            !items.busy() && !mapSession.blocksSimulation() && SDL_GetKeyboardFocus()==window
#ifdef EXTREMIS_DEBUG_MENU
            && !debugMenu.open()
#endif
            ;
        const auto* panel=items.interfaceState();
        if (panel && panel->consumable) {
            items.handleEvent(event, windowId);
            playerInput.handleEvent(event, false);
            return true;
        }
        const bool keypad=panel && panel->screen==interaction::Screen::Code;
        if (pressed && ((event.key.scancode==SDL_SCANCODE_ESCAPE && !keypad) ||
            (classicGameplay && event.key.scancode==SDL_SCANCODE_P))) {
            openMenu(window,renderer,view,dataDirectory,settings,settingsPath,exitCode,sessionTime,playerInput,gameAudio,true,result);
#ifdef EXTREMIS_DEBUG_MENU
            profiler.reset();
            fps.resetInterval();
#endif
            return false; // The old game never consumes menu keys in this frame.
        }
#ifdef EXTREMIS_DEBUG_MENU
        if (pressed && options.shuttleDebug && data && data->level.zoneIndex == 21 &&
            event.key.scancode == SDL_SCANCODE_L &&
            (event.key.mod & SDL_KMOD_CTRL) && (event.key.mod & SDL_KMOD_SHIFT)) {
            std::uint16_t card=0x5005;
            if(survival.inventory().takeSupply(card)==player::Transfer::Capacity)
                survival.inventory().replaceCard(card,0);
            items.debugCompleteSecurities();
            SDL_Log("SHUTTLE DEBUG: card 0x2005 acquired and 16 securities disabled; approach the door again.");
            return true;
        }
        if (pressed && options.destructionDebug && data && data->level.zoneIndex == 21 &&
            event.key.scancode == SDL_SCANCODE_F12) {
            items.debugShortenDestruction();
            SDL_Log("SELF-DESTRUCTION DEBUG: remaining %d units",items.selfDestruction().remaining());
            return true;
        }
        if (data && !vortex::input::closeRequested(event,windowId,true) &&
            !foreignKey &&
            debugMenu.event(event,survival.inventory(),data->level.zoneIndex)) {
            items.clearInput(); playerInput.handleEvent(event,false); playerInput.invalidateContext();
            result.activeEnemies=debugMenu.enemiesEnabled() && enemySystem?&*enemySystem:nullptr;
            return true;
        }
        if (pressed && event.key.scancode == SDL_SCANCODE_F9 && data &&
            data->level.zoneIndex == 29 && result.activeEnemies && !debugMenu.open()) {
            for(std::size_t i=0;i<result.activeEnemies->records().size();++i)
                while(result.activeEnemies->records()[i].health!=0xffff && result.activeEnemies->records()[i].state!=5)
                    result.activeEnemies->hit(i,4,0);
            result.activeEnemies->takeSounds();
            SDL_Log("Debug: lethal MONS9 hit; waiting for normal death completion");
            return true;
        }
#endif
        const bool wasMap=mapSession.modal();
        const bool mapKey = event.type == SDL_EVENT_KEY_DOWN && original_map::toggleKey(event.key.scancode);
        const bool mapBlocked=mapKey && result.activeEnemies && camera && data &&
            result.activeEnemies->blocksInterface(data->level,*camera,levelDoors);
        const bool mapEvent=mapSession.handleEvent(event,windowId,
            camera?&*camera:nullptr,show3D && !items.busy() && SDL_GetKeyboardFocus()==window,
            items.planTransferred(),mapBlocked,originalMap.has_value() && originalHud.has_value(),survival);
        if (wasMap!=mapSession.modal()) { items.clearInput(); playerInput.invalidateContext(); }
        // Releases must clear held UI keys even while the map owns input.
        interaction::Point pointer;
        if (panel && view && event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.windowID == windowId)
            pointer = view->interactionPoint(event.button.x, event.button.y);
        const bool itemEvent=(!mapEvent || event.type==SDL_EVENT_KEY_UP) &&
            items.handleEvent(event,windowId,pointer);
        const bool modalEvent=mapEvent || itemEvent;
        // Observe releases even if the UI owns the event, but never arm UI clicks.
        const bool gameplay=!modalEvent && !items.modal() && !mapSession.blocksSimulation() && show3D && survival.alive();
        if (playerInput.handleEvent(event,gameplay) && classicGameplay && camera &&
            items.requestContextualAction(*camera,doorControl.movementWorld()))
            playerInput.suppressClassicFire();
        if (modalEvent || foreignKey) return true;
        // The extra arsenal is a gameplay-only option; modal UI and focus loss block selection.
        if (pressed && gameplay && !items.busy() && SDL_GetKeyboardFocus()==window &&
            settings.enableMultipleWeaponSlots
#ifdef EXTREMIS_DEBUG_MENU
            && !debugMenu.open()
#endif
        ) {
            if (const auto slot = slotForKey(event.key.scancode)) {
                survival.inventory().selectWeapon(*slot);
                return true;
            }
        }
        survival.handleInput(platform::sdl::survivalInput(event, windowId));
        if (pressed && event.key.scancode==SDL_SCANCODE_F) {
            auto& enabled=settings.render.preferences.floorAndCeiling;
            enabled=!enabled;
            saveUserSettings(settingsPath,settings);
            SDL_Log("Floor/ceiling: %s",enabled ? "textured" : "flat colors");
        }
        if (pressed && classicGameplay && event.key.scancode==SDL_SCANCODE_S) gameAudio.toggleEffects();
#ifdef EXTREMIS_DEBUG_MENU
        if (pressed &&
            (event.key.scancode == SDL_SCANCODE_PAGEDOWN || event.key.scancode == SDL_SCANCODE_PAGEUP)) {
            texturePreview.changeIndex(event.key.scancode == SDL_SCANCODE_PAGEUP ? 1 : -1);
            SDL_SetWindowTitle(window, survival.windowTitle(texturePreview.windowTitle()).c_str());
        }
        if (pressed && !settings.classicControls && event.key.key == SDLK_P) {
            result.showPolygons = !result.showPolygons;
            SDL_Log("Polygon contours: %s", result.showPolygons ? "on" : "off");
        }
#endif
        return true;
    },false,vortex::input::CloseDelivery::forward);
    if (status==vortex::input::PumpStatus::quit) result.running=false;
    return result;
}

void AppSession::openMenu(SDL_Window*& window, SDL_Renderer*& renderer, std::optional<FirstPersonRenderer>& view,
    const std::filesystem::path& dataDirectory, UserSettings& settings, const std::filesystem::path& settingsPath,
    int& exitCode, vortex::ActiveClock& sessionTime, PlayerInput& playerInput,
    GameAudio& gameAudio, bool canResume, EventBatch& result)
{
    if (!canResume) {
        gameAudio.stopEffects();
        vortex::input::resetKeyboard(vortex::input::Discard::keys);
    }
    gameAudio.pause(true);
    playerInput.releaseRelativeMouse();
    const auto menu=showPortMenu(window,renderer,dataDirectory,canResume,settings,settingsPath,
        [&](float gain) { gameAudio.setMasterGain(gain); }, [&] { view.reset(); },
        [&](SDL_Window* replacement) { playerInput.rebindWindow(replacement); });
    const auto choice=menu.choice;
    gameAudio.setMasterGain(settings.audioGain());
    gameAudio.pause(false);
    playerInput.setClassicControls(settings.classicControls);
    survival.inventory().setMultipleWeaponSlots(settings.enableMultipleWeaponSlots);
    items.clearInput();mapSession.clearInput();playerInput.invalidateContext();
    vortex::input::resetKeyboard(vortex::input::Discard::keys);
    sessionTime.sample(SDL_GetTicks()); // Never simulate time spent in the menu.
    if (choice==PortMenuChoice::Exit || choice==PortMenuChoice::Error) {
        if (choice==PortMenuChoice::Error) exitCode=1;
        result.running=false;
    } else if (choice==PortMenuChoice::Continue && data) {
        result.checkpoint=menu.checkpoint;
        result.restartRequested=true;
    } else if (choice==PortMenuChoice::NewGame && data) {
        gameAudio.stopEffects();
        const auto intro = playNewGameIntro(window, renderer, dataDirectory, settings);
        if (intro==StartupCreditsResult::Quit || intro==StartupCreditsResult::Error) {
            if (intro==StartupCreditsResult::Error) exitCode=1;
            result.running=false;
        } else result.restartRequested=true;
        sessionTime.sample(SDL_GetTicks());
        vortex::input::resetKeyboard(vortex::input::Discard::keys);
    }
}
}
