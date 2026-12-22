#include "app_session.h"

#include "app/session/shuttle_session.h"
#include "app/session/victory_session.h"
#include "app/startup/user_settings.h"
#include "extremis/audio/game_audio.h"
#include "extremis/cinematics/level22_communication.h"
#include "extremis/cinematics/playback_result.h"
#include "extremis/cinematics/player_death.h"
#include "extremis/diagnostics/shot_trace.h"
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/world/door_control.h"
#include "extremis/world/objet_collision.h"
#include "platform/sdl/input/player_input.h"
#ifdef EXTREMIS_DEBUG_MENU
#include "app/diagnostics/debug_menu.h"
#include "platform/sdl/video/frame_profiler.h" // VORTEX_DEBUG_PROFILER_V1
#endif

#include <SDL3/SDL.h>
#include <vortex/input/sdl_input.h>
#include <vortex/platform/sdl_presentation.h>
#include <vortex/render/first_person/decals/decal_material.h>

#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace app {
namespace {
// Drain once after movement and again after the action update, before the HUD.
void playEnemySounds(enemies::System* active, GameAudio& audio)
{
    if (!active) return;
    for (const auto sound : active->takeSounds()) audio.enemyEffect(sound);
}

// During gameplay only Continue resumes the loop. Startup handles SkipAll separately.
bool resumeAfterSequence(StartupCreditsResult result, int& exitCode)
{
    if (result == StartupCreditsResult::Error) exitCode = 1;
    return result == StartupCreditsResult::Continue;
}
} // namespace

AppSession::AppSession(bool vitalsDebug) : survival(vitalsDebug)
{}

bool AppSession::pollDisclosure(SDL_Window* window, GameAudio& audio, PlayerInput& input,
                                DoorControl& doorControl, vortex::ActiveClock& clock)
{
    bool dismiss = false;
    const auto id = SDL_GetWindowID(window);
    const auto status = vortex::input::pollWindow(id, [&](const SDL_Event& event) {
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.windowID == id)
            dismiss = true;
        return true;
    }, true);
    if (status == vortex::input::PumpStatus::quit) return false;
    if (!dismiss) {
        SDL_Delay(16);
        return true;
    }
    pendingDisclosure = nullptr;
    audio.confirmItemSelection();
    vortex::input::resetKeyboard();
    input.invalidateContext();
    items.clearInput();
    doorControl.beginFrame(false);
    clock.sample(SDL_GetTicks());
    return true;
}

void AppSession::updateEnemies(enemies::System& active, PlayerInput& input, const DoorControl& doors,
                               double seconds, bool simulationActive)
{
    const player::MovementConstraint avoidEnemies = [&](const Camera& before, Camera& after) {
        active.constrainPlayer(data->level, before, after, doors.staticWorld());
    };
    active.update(data->level, *camera, doors.movementWorld(), survival.vitals(),
                  seconds, simulationActive && survival.alive(),
                  [&](double step) { input.move(*camera, step, active.reacting(), avoidEnemies); },
                  [&] { input.recoil(*camera, avoidEnemies); }, levelDoors, spriteScene ? &*spriteScene : nullptr);
}

hud::State AppSession::updateCombat(enemies::System* active, PlayerInput& input, const DoorControl& doors,
                                    GameAudio& audio, double seconds, bool simulationActive, bool modalBlocked,
                                    std::uint16_t gameplayTicks)
{
    const auto trigger = input.takeFireTrigger();
    const bool enabled = simulationActive && survival.alive() && input.fireReady() &&
                         originalHud && weaponGraphicsReady;
    extremis::shot_trace::event("update", "dt_ms=%.3f gameplay_ticks=%u active=%d modal=%d held=%d pressed=%d level=%u",
        seconds * 1000, unsigned(gameplayTicks), enabled, modalBlocked, trigger.held, trigger.pressed,
        data ? data->level.zoneIndex + 1 : 0u);
    const auto fired = weaponFire.update(camera ? *camera : Camera{}, doors.staticWorld(),
                                         survival.inventory(), trigger, enabled, seconds,
                                         active, doors.projectileLeaves());
    if (fired == player::FireResult::Fired) audio.fireWeapon(survival.inventory().weapon());
    else if (fired == player::FireResult::Empty || fired == player::FireResult::Full) audio.emptyWeapon();
    playEnemySounds(active, audio);

    auto hudState = survival.hudState();
    if (active && camera && data) {
        hudState.slimePhase = active->effects().slimePhase();
        hudState.detector = detector::scan(data->level, active->records(), *camera,
                                           active->simulationTicks(), survival.inventory().detectorEnabled());
    }
    hudState.firing = weaponFire.firing();
    hudState.barrelPhase = weaponFire.barrelPhase();
    return hudState;
}

void AppSession::run(SDL_Window*& window, SDL_Renderer*& renderer, const LaunchOptions& options,
    const std::filesystem::path& dataDirectory, UserSettings& settings, const std::filesystem::path& settingsPath, int& exitCode,
    const continuation::Checkpoint* checkpoint)
{
#ifdef EXTREMIS_DEBUG_MENU
    platform::sdl::video_profiling::FrameProfiler profiler;
#endif
    std::optional<FirstPersonRenderer> view;
    const auto buildView=[&] {
        view.emplace(renderer,&settings.render
#ifdef EXTREMIS_DEBUG_MENU
            ,&profiler
#endif
        );
        view->setEnhancedMapPreference(&settings.enhancedMap);
        view->setSimplifiedNamesPreference(&settings.simplifiedNames);
        if (interactionRenderer) interactionRenderer->setSimplifiedNamesPreference(&settings.simplifiedNames);
        if (data) {
            view->enableRenderWorkers();
            view->setRaycastLevel(data->level);
        }
    };
    buildView();
    game_lab::Level emptyLevel;
    DoorControl doorControl(collisionWorld, levelDoors, data ? data->level : emptyLevel);
    // The constraint is stored in PlayerInput. Keep the sampled tint alive until input is destroyed.
    extremis::PaletteTint lamp;
    PlayerInput playerInput(window, doorControl);
    playerInput.setObjectConstraint([this, &settings, &lamp](const Camera& before, Camera& candidate) {
        if (!data) return;
        const auto location = collision::locate(data->level, {before.x, before.y}, before.sector);
        if (!location) return;
        lamp = extremis::lampTint(data->level, location->sector, candidate.x, candidate.y,
                                  settings.render.preferences.lighting != LightingMode::Off);
        const auto corrected = collision::constrainObjets(data->level, location->sector,
            {before.x, before.y}, {candidate.x, candidate.y}, spriteScene ? &*spriteScene : nullptr);
        candidate.x = corrected.x;
        candidate.y = corrected.y;
    });
    playerInput.setClassicControls(settings.classicControls);
    survival.inventory().setMultipleWeaponSlots(settings.enableMultipleWeaponSlots);
    GameAudio gameAudio;
    gameAudio.setMasterGain(settings.audioGain());
    if (data) gameAudio.load(dataDirectory);
    std::optional<player::DeathPresentation> deathPresentation;
    if(data && originalHud) {
        try { deathPresentation.emplace(player::loadDeathResources(dataDirectory)); }
        catch(const std::exception& error) { SDL_Log("Original death presentation unavailable: %s",error.what()); }
    }
#ifdef EXTREMIS_DEBUG_MENU
    DebugMenu debugMenu;
    if (data) {
        try { debugMenu.load(std::filesystem::u8path(options.labPath)); }
        catch (const std::exception& error) { SDL_Log("Debug catalog: %s",error.what()); }
    }
#endif
    VictorySession victory;
    extremis::PowerSurge powerSurge;
    std::optional<ItemSession::Travel> shuttleTravel;
    bool running = true;
    bool terminalMenu = false;
    // The first and subsequent death frames both take over the whole iteration.
    const auto consumeDeathFrame = [&running, &terminalMenu, &exitCode](DeathFrame frame) {
        if (frame == DeathFrame::Inactive) return false;
        if (frame == DeathFrame::Finished) terminalMenu = true;
        if (frame == DeathFrame::Error) {
            exitCode = 1;
            running = false;
        }
        return true;
    };
    bool showPolygons = false;
    const bool show3D = camera.has_value();
    const bool traceSurge = SDL_getenv("EXTREMIS_SURGE_TRACE") != nullptr;
    bool lastSurgeActive = false;
    const char* goreFlag = SDL_getenv("EXTREMIS_ENHANCED_GORE");
    bool goreMasksPrepared = false;
    // The preference may first become active after returning from the menu.
    const auto prepareGore = [&settings, goreFlag, &goreMasksPrepared] {
        const bool enabled = settings.render.preferences.effectiveGore(goreFlag);
        if (enabled && !goreMasksPrepared) {
            vortex::decals::warmupMasks();
            goreMasksPrepared = true;
        }
        return enabled;
    };
    if (data) prepareGore();
    vortex::ActiveClock sessionTime(true,SDL_GetTicks());
#ifdef EXTREMIS_DEBUG_MENU
    // VORTEX_DEBUG_FPS_V1: FPS of actually presented gameplay frames.
    vortex::PresentRate fps{500000000ULL};
#endif
    if (extremis::shot_trace::mode) {
        const auto vsync=vortex::presentation::syncInterval(renderer);
        const auto display=vortex::presentation::displayInfo(window,{},false);
        extremis::shot_trace::event("renderer", "name=%s vsync=%d known=%d refresh_hz=%.3f",
                                    SDL_GetRendererName(renderer), vsync.value_or(0), bool(vsync),
                                    double(display.refreshHz));
    }
    bool announced=false;
    while (running) {
        if (trial_ && !trial_->running([&]{ SDL_PumpEvents(); SDL_Delay(12); sessionTime.sample(SDL_GetTicks()); })) break;
        if (extremis::shot_trace::mode) ++extremis::shot_trace::frame;
#ifdef EXTREMIS_DEBUG_MENU
        profiler.beginFrame();
#endif
        auto* const loadedEnemies = enemySystem ? &*enemySystem : nullptr;
        if (pendingDisclosure) {
            if (!presentFrame(renderer, *view, survival.hudState(), loadedEnemies,
                              show3D, showPolygons, true, {}
#ifdef EXTREMIS_DEBUG_MENU
                              ,debugMenu,fps.value(),profiler
#endif
                              )) {
                exitCode=1;
                break;
            }
            if (!pollDisclosure(window, gameAudio, playerInput, doorControl, sessionTime)) break;
            continue;
        }

        EventBatch events{true, false, false, showPolygons, loadedEnemies};
#ifdef EXTREMIS_DEBUG_MENU
        if (!debugMenu.enemiesEnabled()) events.activeEnemies = nullptr;
#endif
        const bool wasItemModal = items.modal();
        mapSession.beginFrame(data ? data->level.zoneIndex : 0);
        if (checkpoint) {
            events.checkpoint=std::exchange(checkpoint,nullptr);
            events.restartRequested=true;
        } else if (terminalMenu) {
            openMenu(window,renderer,view,dataDirectory,settings,settingsPath,exitCode,sessionTime,playerInput,gameAudio,false,events);
            terminalMenu=false;
#ifdef EXTREMIS_DEBUG_MENU
            profiler.reset();
            fps.resetInterval();
#endif
        } else if (!shuttleTravel) {
            events=pollEvents(window,renderer,view,options,dataDirectory,settings,settingsPath,exitCode,sessionTime,
                playerInput,gameAudio,doorControl,deathPresentation ? &*deathPresentation : nullptr,
                victory,show3D,events
#ifdef EXTREMIS_DEBUG_MENU
                , debugMenu,profiler,fps
#endif
            );
        }
        if (!events.running) break;

        const bool restartRequested = events.restartRequested;
        showPolygons = events.showPolygons;
        // pollEvents updates the selection immediately when the debug menu toggles enemies.
        auto* const activeEnemies = events.activeEnemies;
        if (!view) buildView();
        const double elapsedSeconds = double(sessionTime.sample(SDL_GetTicks())) / 1000.0;
        if (deathPresentation && deathPresentation->active() && !restartRequested) {
            const auto death=advanceDeathPresentation(window,renderer,*view,*deathPresentation,
                gameAudio,playerInput,doorControl,victory,elapsedSeconds,events.deathKey);
            if (consumeDeathFrame(death)) continue;
        }
#ifdef EXTREMIS_DEBUG_MENU
        const bool debugPaused = debugMenu.open();
#else
        constexpr bool debugPaused = false;
#endif
        const bool inputActive = camera && show3D && !debugPaused && SDL_GetKeyboardFocus() == window;
        // Resolve context changes before polling continuous WASD/Shift state.
        if (!restartRequested) {
            const bool canInteract = !shuttleTravel && inputActive && !mapSession.blocksSimulation();
            const bool inventoryBlocked = canInteract && items.inventoryRequested() && activeEnemies && data &&
                activeEnemies->blocksInterface(data->level, *camera, levelDoors);
            items.update(camera ? &*camera : nullptr, canInteract, doorControl.movementWorld(),
                         survival, gameAudio, &doorControl, elapsedSeconds, inventoryBlocked, settings.ignoreLockerCodes);
            const auto* panel = items.interfaceState();
            if (panel && panel->consumable && (!interactionRenderer || !interactionRenderer->hasMovie(*panel->consumable)))
                items.finishUseMovie();
        }
        if (items.takeBombPlacement() && data && camera && camera->sector) {
            const auto index = *camera->sector;
            const auto& sector = data->level.sectors.at(index);
            placedBomb.place(static_cast<std::uint16_t>(index),static_cast<std::uint16_t>(std::lround(camera->x)-sector.gx),
                                   static_cast<std::uint16_t>(std::lround(camera->y)-sector.gy));
            survival.postMessage(messages::Id::BombWarning);
        }
        const bool arrivingByShuttle=shuttleTravel.has_value();
        auto travel=items.takeTravel();
        if (shuttleTravel) travel = std::exchange(shuttleTravel, std::nullopt);
#ifdef EXTREMIS_DEBUG_MENU
        if (auto requested=debugMenu.takeTravel()) {
            travel=requested;
            // Dismiss an interrupted interface without resetting collected items.
            items.setAvailable(false);
            items.setAvailable(interactionRenderer.has_value() && originalHud.has_value());
            mapSession=original_map::Session{};
        }
#endif
        if(restartRequested) {
            powerSurge = {};
            placedBomb = {};
            bombFrame = {};
            bombScene.objects.clear();
            generatorTicks = 0;
            travel=events.checkpoint
                ? ItemSession::Travel{events.checkpoint->zone,events.checkpoint->start}
                : ItemSession::Travel{0,{0,300,320,180}};
        }
        if (travel) {
            transferLevel(window, renderer, options, *travel, restartRequested, arrivingByShuttle,
                running, *view, doorControl, playerInput, gameAudio,
                deathPresentation ? &*deathPresentation : nullptr, victory,events.checkpoint
#ifdef EXTREMIS_DEBUG_MENU
                , debugMenu
#endif
            );
            if (restartRequested && !running) exitCode=1;
            survival.inventory().setMultipleWeaponSlots(settings.enableMultipleWeaponSlots);
            // DOS codes define the equipped gun; add earlier guns only for enabled multi-slots.
            if (running && restartRequested && events.checkpoint && settings.enableMultipleWeaponSlots)
                survival.inventory().populatePreviousWeaponSlots();
            sessionTime.sample(SDL_GetTicks());
            continue; // Never simulate with elapsed time or input from the old world.
        }
        const bool itemTransition=wasItemModal!=items.modal();
        if (itemTransition) playerInput.invalidateContext();
        const bool modalBlocked = debugPaused || items.modal() || itemTransition || mapSession.blocksSimulation();
        const bool simulationActive = inputActive && !modalBlocked;
        mapSession.update(debugPaused?0:elapsedSeconds,SDL_GetKeyboardFocus()==window);
        texturePreview.update(modalBlocked?0:elapsedSeconds);
        if (spriteScene && !modalBlocked) spriteAnimation.update(*spriteScene, elapsedSeconds);
        if (spriteScene && simulationActive) decorativeAnimation.update(*spriteScene, elapsedSeconds);
        const Camera beforeMovement=camera.value_or(Camera{});
        playerInput.setAudioEnabled(gameAudio.enabled());
        lamp = data && camera
            ? extremis::lampTint(data->level, camera->sector.value_or(~0u), camera->x, camera->y,
                                 settings.render.preferences.lighting != LightingMode::Off)
            : extremis::PaletteTint{};
        if (!playerInput.update(camera ? &*camera : nullptr, show3D && survival.alive() && !modalBlocked,
                                modalBlocked?0:elapsedSeconds,activeEnemies && data)) {
            SDL_Log("Player input failed: %s", SDL_GetError());
            exitCode = 1;
            break;
        }

        if (enemySystem) {
            const bool enabled = prepareGore();
            // The simulation is about to delete world paint. Visibility never invalidates it.
            if (!enabled && !enemySystem->goreDecals().empty()) view->clearSurfacePaint();
            enemySystem->setEnhancedGore(enabled);
        }
        const bool doorReady = doorControl.beginFrame(
            simulationActive && survival.alive() && playerInput.fireReady());
        const auto gameplayTicks = doorReady ? doorControl.gameplayTicks() : std::uint16_t(0);
        if (activeEnemies && camera && data) {
            if (doorReady)
                activeEnemies->updateGenerators(data->level, *camera, gameplayTicks, generatorTicks);
            updateEnemies(*activeEnemies, playerInput, doorControl, elapsedSeconds, simulationActive);
        }
        if (doorReady && activeEnemies && camera)
            doorControl.requestEnemyDoors(activeEnemies->doorRequestCandidates(), *camera);
        if(activeEnemies && activeEnemies->terminalDefeated()) {
            const auto result=victory.update(true,[&]() {
                return playVictory(window,renderer,options.labPath,*view,
                    gameAudio,playerInput,doorControl,*activeEnemies);
            },[&]() { terminalMenu=true; });
            sessionTime.sample(SDL_GetTicks());
            vortex::input::resetKeyboard(); items.clearInput(); playerInput.invalidateContext();
            if (!resumeAfterSequence(result, exitCode)) break;
            continue; // No remaining simulation, audio dispatch or gameplay rendering.
        }
        // One connection correction for the aggregate player update, never
        // inside the enemy/posture substeps. Then the common DOS door delta.
        if (simulationActive && survival.alive() && playerInput.fireReady() && camera) {
            if (doorControl.constrainPlayer(beforeMovement,*camera))
                survival.postMessage(messages::Id::PortalLocked);
            if (doorReady) doorControl.updateDoors();
            else doorControl.rebuildWorld();
        }
        const double effectiveMovement=camera ? std::hypot(camera->x-beforeMovement.x,camera->y-beforeMovement.y) : 0;
        playEnemySounds(activeEnemies, gameAudio);
        if (doorReady && data && camera) {
            try { updateBomb(dataDirectory,gameAudio,gameplayTicks); }
            catch (const std::exception& error) {
                SDL_Log("Bomb presentation failed: %s",error.what());
                exitCode=1;
                break;
            }
        }
        if (survival.update(elapsedSeconds,simulationActive,gameAudio,playerInput.running() && effectiveMovement>0,
                            deathPresentation.has_value(),gameplayTicks))
            SDL_SetWindowTitle(window,survival.windowTitle(texturePreview.windowTitle()).c_str());
        // Oxygen and damage can change the player's state during survival.update.
        const bool stillPlaying = simulationActive && survival.alive();
        const bool destructionRunning = doorReady && stillPlaying && !items.busy() &&
                                        items.selfDestruction().active();
        items.updateSelfDestruction(gameplayTicks, destructionRunning);
        const bool surgeAlarm = stillPlaying && powerSurge.updateElapsed(elapsedSeconds);
        if (stillPlaying) {
            if (traceSurge && surgeAlarm != lastSurgeActive) {
                SDL_Log("SURGE TRACE: active=%d ticks_ns=%llu frame_ms=%.3f shared_ticks=%u darkness=%u",
                        surgeAlarm, static_cast<unsigned long long>(SDL_GetTicksNS()), elapsedSeconds * 1000,
                        unsigned(gameplayTicks), powerSurge.tint().percent);
            }
            lastSurgeActive = surgeAlarm;
        }
        if (surgeAlarm) survival.postMessage(messages::Id::PowerSurge);
        gameAudio.destructionAlarm((doorReady && bombFrame.alarm) || surgeAlarm ||
                                   (destructionRunning && !items.selfDestruction().expired()));
        if (destructionRunning) survival.postDestruction(items.selfDestruction().remaining());

        const bool canStartSequence = stillPlaying && !items.busy() && data && camera;
        if (canStartSequence && communication::trigger(data->level,camera->sector.value_or(~0u))) {
            const auto result=playCommunication(window,renderer,options.labPath,
                *view,gameAudio,playerInput,doorControl,sessionTime);
            if (!resumeAfterSequence(result, exitCode)) break;
            continue; // Discard modal elapsed time; no campaign simulation inside show().
        }
        if (canStartSequence && shuttle::trigger(data->level,camera->sector.value_or(~0u))) {
            const auto result=playShuttle(window,renderer,options.labPath,
                gameAudio,playerInput,doorControl,shuttleTravel);
            doorControl.resetLevel();sessionTime.sample(SDL_GetTicks());
            if (!resumeAfterSequence(result, exitCode)) break;
            continue;
        }
        const auto death=beginDeathPresentation(renderer,options.labPath,*view,
            deathPresentation ? &*deathPresentation : nullptr,gameAudio,playerInput,doorControl);
        if (consumeDeathFrame(death)) continue;
        if (simulationActive) view->advanceLighting(elapsedSeconds);
        const auto hudState = updateCombat(activeEnemies, playerInput, doorControl, gameAudio,
                                           elapsedSeconds, simulationActive, modalBlocked, gameplayTicks);
        // A door cue belongs to the room the player occupies, not to the entire level.
        // Invalid sector deliberately silences door movement (the audio tests retain the legacy default).
        const unsigned listenerSector=data && camera && camera->sector ? *camera->sector :
                                      data ? unsigned(data->level.sectors.size()) : 0u;
        gameAudio.update(data ? data->level : emptyLevel, levelDoors, playerInput.footsteps(),doorReady,listenerSector);
        doorControl.resetCounter(); // Separate from the earlier read; rendering belongs to the next interval.
        // Resolve moving decals after the DOS door state has advanced,
        // even on frames without an enemy simulation tick.
        if (activeEnemies && data) activeEnemies->syncGoreSurfaces(data->level,levelDoors);
        if (!presentFrame(renderer,*view,hudState,activeEnemies,
                          show3D,showPolygons,modalBlocked,extremis::ambientTint(lamp,powerSurge.tint(),
                              survival.inventory().batteryMode()==player::BatteryMode::Optics)
#ifdef EXTREMIS_DEBUG_MENU
                          ,debugMenu,fps.value(),profiler
#endif
                          )) {
            SDL_Log("Rendering failed: %s", SDL_GetError());
            exitCode = 1;
            break;
        }

        if (trial_ && !announced) {
            trial_->presented();
            announced=true;
            if (trial_->capture) break;
        }
#ifdef EXTREMIS_DEBUG_MENU
        // Sample after SDL_RenderPresent, so its cost is reflected in FPS.
        if (data && show3D && camera && !debugMenu.open() && !mapSession.state()) {
            fps.recordPresent(SDL_GetTicksNS());
            profiler.endFrame();
        } else {
            fps.resetInterval();
            profiler.reset();
        }
#endif
    }
}

bool AppSession::hasLevel() const
{
    return data.has_value();
}

std::string AppSession::windowTitle() const
{
    return survival.windowTitle(texturePreview.windowTitle());
}
} // namespace app
