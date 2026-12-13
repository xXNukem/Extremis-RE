#include <vortex/core/math/random.h>
#include <vortex/input/sdl_input.h>
#include <vortex/audio/mixer.h>
#include <vortex/platform/sdl_presentation.h>
#include <vortex/audio/sdl_player.h>
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "platform/sdl/video/render_state.h"
#ifdef EXTREMIS_VORTEX_GPU
#include "vortex/gpu/diagnostics.h"
#endif
#include <cstddef>
#include <functional>
#include <filesystem>
#include <optional>
#include <utility>
#include "extremis/render/first_person/presentation/view_scale.h"
#include "app/startup/port_menu.h"
#include "app/startup/port_menu_state.h"
#include "port_menu_view.h"
#include "extremis/resources/audio_data.h"
#include "extremis/ui/original_font.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {
using vortex::math::hash32;
using app::menu_detail::renderPortMenu;

#include "port_menu_data_pulse.inc"
#include "port_menu_navigation.inc"

struct InputReset {
    ~InputReset() {
        vortex::input::resetKeyboard(vortex::input::Discard::keysAndPointer);
    }
};

// The original DOS code-entry key sound is BANK.DSS effect 28.
// Read it from the player's own DATA directory; never embed copyrighted game audio.
// The previously approved menu hover cue uses its independent 48 kHz stream.
class MenuAudio {
public:
    MenuAudio(const std::filesystem::path& dataDirectory, float gain) : sounds_(gain) {
        std::string error;
        static const auto pcm=vortex::audio::pcm16ToFloat(dataPulse);
        sounds_.load(0,48000,{pcm.begin(),pcm.end()},1.f,0,error);
        if (dataDirectory.empty()) return;
        try {
            auto bank=audio::loadBank(dataDirectory/"BANK.DSS");
            // Both effects belong to the original DOS cabinet interface:
            // 28 = code-entry key, 12 = cabinet selection confirmation.
            constexpr std::array<std::size_t,2> effectIds{{28,12}};
            for (std::size_t index=0;index<effectIds.size();++index) {
                const auto id=effectIds[index];
                if (bank.size()<=id || bank[id].sample.pcm.empty()) {
                    SDL_Log("Port menu: BANK.DSS lacks original effect %zu",id);
                    continue;
                }
                auto& effect=bank[id];
                if (!sounds_.load(index+1,int(effect.sample.rate),std::move(effect.sample.pcm),
                                  float(effect.volume)/256.f,32,error))
                    SDL_Log("Port menu original BANK[%zu] failed: %s",id,error.c_str());
            }
        } catch (const std::exception& e) {
            SDL_Log("Port menu original BANK.DSS key unavailable: %s",e.what());
        }
    }
    void setVolume(float gain) { sounds_.setGain(gain); }
    void hover() {
        if (SDL_GetTicksNS() < transitionProtectedUntil_) return;
        if (sounds_.ready(0) && !sounds_.play(0))
            SDL_Log("Port menu hover audio failed: %s",SDL_GetError());
    }
    // DOS interfaceKey() uses BANK[28] for both code-entry and delete keys.
    void enter() { playOriginal(1); }
    void back() { playOriginal(1); }
    // Cabinet confirmation BANK[12]: a value actually changed, not just a row selection.
    void adjust() { playOriginal(2,true); }

private:
    void playOriginal(std::size_t index,bool interruptHover=false) {
        transitionProtectedUntil_=SDL_GetTicksNS()+180000000ULL;
        if (interruptHover) sounds_.stop(0);
        if (sounds_.ready(index) && !sounds_.play(index))
            SDL_Log("Port menu original BANK sound failed: %s",SDL_GetError());
    }
    vortex::audio::QueuedSounds<3> sounds_;
    Uint64 transitionProtectedUntil_=0;

};

} // namespace

// The port offers integer DOS presets plus the maximum physical display
// size. Only an existing exclusive mode needs a window change.
static bool applyVideoWindowSize(SDL_Window* window,PortMenuState& state,VideoRenderMode& output)
{
    if (!vortex::presentation::useDesktopFullscreen(window)) {
        SDL_Log("VIDEO: cannot return to desktop fullscreen: %s",SDL_GetError());
        return false;
    }
    const auto display=vortex::presentation::displayInfo(window,{1920,1080},false);
    state.setAppliedVideoSize(display.drawable.width,display.drawable.height);
    output=state.selectedRenderMode();
    SDL_Log("VORTEX VIDEO: selected %d x %d %s; renderer scale=%d; display max=%d x %d",
            output.requestedSize.width,output.requestedSize.height,
            output.nativeMax?"(MAX)":"(DOS pixels)",output.renderScale,display.desktop.width,display.desktop.height);
    return true;
}

static void configureVideoModes(SDL_Window* window,PortMenuState& state)
{
    const auto display=vortex::presentation::displayInfo(window,{1920,1080});
    state.setDisplaySize(display.desktop.width,display.desktop.height);
    state.setAppliedVideoSize(display.drawable.width,display.drawable.height);
    const auto aspect=extremis::selectedAspect(state.aspectChoice(),display.maximum.width,display.maximum.height);
    std::vector<PortVideoMode> modes;
    extremis::displayProfile.modes(display.maximum,aspect,maxDosResolutionScale,[&](auto size,bool native) {
        modes.push_back({size.width,size.height,1.f,native,!native});
    });
    state.setAvailableVideoModes(std::move(modes));
    state.restoreResolution();
}

SDL_Renderer* createPortRenderer(SDL_Window* window, const UserSettings& settings)
{
    std::string fallback;
    SDL_Renderer* renderer=platform::sdl::createBackendRenderer(window,settings.backend,
#ifdef EXTREMIS_VORTEX_GPU
        validateFirstPersonGpu,
#else
        nullptr,
#endif
        &fallback);
    if (!renderer) return nullptr;
    const char* api=platform::sdl::activeGpuApi(renderer);
    SDL_Log("Vortex renderer: %s (%s)",api?"GPU":"CPU",api?api:"CPU");
    if(!fallback.empty()) {
        auto message=std::string(localization::byId("options.gpu_fallback",settings.language))+"\n"+fallback;
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING,"Extremis RE",message.c_str(),window);
    }

#ifdef SDL_PLATFORM_MACOS
    vortex::presentation::setMetalDrawableCount(renderer,2);
#endif

    return renderer;
}

void initializePortVideo(SDL_Window* window, SDL_Renderer* renderer, UserSettings& settings)
{
    PortMenuState state(false,settings,renderer);
    configureVideoModes(window,state);
    settings.render.mode=state.selectedRenderMode();
    applyPreferredVSync(renderer,settings);
}

PortMenuResult showPortMenu(SDL_Window*& window, SDL_Renderer*& renderer,
                            const std::filesystem::path& dataDirectory,bool inGame,
                            UserSettings& settings, const std::filesystem::path& settingsPath,
                            const std::function<void(float)>& onVolumeChanged,
                            const std::function<void()>& releaseScene,
                            const std::function<void(SDL_Window*)>& rebindInput)
{
    if (!window || !renderer) return PortMenuChoice::Error;
    vortex::presentation::RenderState restore(renderer,vortex::presentation::BlendState::Preserve);
    const auto configureMenu=[&] { return restore.valid() &&
        vortex::presentation::logicalCanvas(renderer,640,400) &&
        SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND); };
    if (!configureMenu())
        return PortMenuChoice::Error;

    InputReset resetInput;
    std::unique_ptr<original_font::Font> font;
    const auto loadFont=[&] {
        if (dataDirectory.empty()) return;
        try {font=std::make_unique<original_font::Font>(renderer,dataDirectory/"CASQUE.SPR");}
        catch (const std::exception& e) {SDL_Log("Port menu font fallback: %s",e.what());}
    };
    loadFont();
    MenuAudio audio(dataDirectory,settings.audioGain());
    PortMenuState state(inGame,settings,renderer);
    configureVideoModes(window,state);
    auto& mode=settings.render.mode;
    const auto storedMode=mode;
    mode=state.selectedRenderMode();
    if (storedMode.renderScale!=mode.renderScale || storedMode.nativeMax!=mode.nativeMax)
        saveUserSettings(settingsPath,settings);
    unsigned selectedResolution=state.resolutionChoice();
    unsigned selectedAspect=state.aspectChoice();
    double seconds=0.,selectionChangedAt=0.;
    const std::uint32_t effectSeed=hash32(std::uint32_t(SDL_GetTicksNS()));
    std::uint32_t selectionSeed=hash32(effectSeed ^ 0x51409a6du);
    unsigned selectionCount=0;
    const auto valuesOnPage=[&]() {
        std::string labels;
        for (unsigned row=0;row<state.rowCount();++row) {
            labels+=state.label(row);
            labels+='\n';
        }
        return labels;
    };
    vortex::input::TextInput passwordInput(window);
    auto appliedPreference=settings.backend;
    bool rendererReady=true;
    const auto selectionChanged=[&](PortMenuPage previousPage,unsigned previousSelection,
                                    const std::string& previousValues) {
        const bool changedPage=state.page()!=previousPage;
        if (state.page()==PortMenuPage::Video) {
            const bool aspectChanged=state.aspectChoice()!=selectedAspect;
            if (aspectChanged) configureVideoModes(window,state);
            if (state.resolutionChoice()!=selectedResolution || aspectChanged) {
                const bool supported=applyVideoWindowSize(window,state,mode);
                state.setVideoModeAvailable(supported);
                if (supported) {
                    selectedAspect=state.aspectChoice();
                    selectedResolution=state.resolutionChoice();
                } else {
                    state.setVideoChoices(selectedAspect,selectedResolution);
                    configureVideoModes(window,state);
                }
            }
        }
        const bool changedValue=!changedPage && valuesOnPage()!=previousValues;
        if (changedValue && state.page()!=PortMenuPage::Password) {
            if (state.page()==PortMenuPage::Audio) {
                audio.setVolume(settings.audioGain());
                if (onVolumeChanged) onVolumeChanged(settings.audioGain());
            }
            saveUserSettings(settingsPath,settings);
            if (settings.backend!=appliedPreference) {
                const auto* overrideValue=SDL_getenv("EXTREMIS_RENDER_BACKEND");
                const auto previousPreference=appliedPreference;
                const auto oldRequest=platform::sdl::requestedBackend(appliedPreference,overrideValue);
                const auto request=platform::sdl::requestedBackend(settings.backend,overrideValue);
                appliedPreference=settings.backend;
                const bool wantsGpu=request!=platform::sdl::RenderBackend::CPU;
                if (oldRequest!=request && wantsGpu!=(state.activeApi()!=nullptr)) {
#ifdef EXTREMIS_VORTEX_GPU
                    const auto traceSwitch=[&](const char* operation) {
                        vortex::gpu::traceOperation(operation,vortex::gpu::presenterDevice(renderer));
                    };
                    traceSwitch("switch: release menu font");
#endif
                    using namespace vortex::presentation;
                    WindowFactory factory=nullptr;
#ifdef EXTREMIS_VORTEX_GPU
                    if (!wantsGpu && vortex::gpu::requiresSoftwareWindow(renderer))
                        factory=vortex::gpu::createSoftwarePresentationWindow;
#endif
                    const auto change=replaceRenderer(window,renderer,restore,[&] {
                        font.reset();
#ifdef EXTREMIS_VORTEX_GPU
                        traceSwitch("switch: release scene");
#endif
                        if (releaseScene) releaseScene();
#ifdef EXTREMIS_VORTEX_GPU
                        traceSwitch("switch: destroy SDL renderer");
#endif
                    },[&](SDL_Window* target) {
#ifdef EXTREMIS_VORTEX_GPU
                        vortex::gpu::traceOperation("switch: renderer destroyed; recreate");
#endif
                        return createPortRenderer(target,settings);
                    },[&](SDL_Window* target) {
                        passwordInput.rebindWindow(target);
                        if (rebindInput) rebindInput(target);
                        SDL_Log("Vortex renderer: CPU (CPU)");
                    },factory);
                    if (change==RendererChange::rejected) {
                        SDL_LogError(SDL_LOG_CATEGORY_VIDEO,"Software window creation failed: %s",SDL_GetError());
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,SDL_GetWindowTitle(window),SDL_GetError(),window);
                        appliedPreference=settings.backend=previousPreference;
                        saveUserSettings(settingsPath,settings);
                        return;
                    }
                    state.setRenderer(renderer);
                    rendererReady=change==RendererChange::ready && configureMenu();
#ifdef EXTREMIS_VORTEX_GPU
                    vortex::gpu::traceOperation("switch: configure replacement",vortex::gpu::presenterDevice(renderer),
                                                rendererReady ? nullptr : SDL_GetError());
#endif
                    if (!rendererReady) { restore.rebind(nullptr); return; }
                    applyPreferredVSync(renderer,settings);
                    loadFont();
                }
            }
        }
        if (!changedPage && !changedValue && state.selection()==previousSelection) return;
        selectionChangedAt=seconds;
        selectionSeed=hash32(effectSeed ^ ++selectionCount*0x9e3779b9u ^
                             std::uint32_t(SDL_GetTicksNS()));
        if (changedPage) {
            // Page depth, rather than row movement, determines the transition cue.
            const auto depth=[](PortMenuPage page) {
                return page==PortMenuPage::Main?0:page==PortMenuPage::Options?1:2;
            };
            if (depth(state.page())>depth(previousPage)) audio.enter();
            else audio.back();
        } else if (changedValue) audio.adjust();
        else audio.hover();
    };
    std::optional<Uint64> responseStarted;
    vortex::input::WindowClock clock(SDL_GetWindowID(window),
        (SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0,SDL_GetTicksNS());
    PortMenuResult result=PortMenuChoice::None;
    const auto handle=[&](SDL_Event& event) {
        const auto windowId=SDL_GetWindowID(window);
        if (event.type==SDL_EVENT_RENDER_DEVICE_RESET && event.render.windowID==windowId)
            applyPreferredVSync(renderer,settings);
        if (!clock.active()) return true;
        if (event.type==SDL_EVENT_KEY_DOWN && event.key.windowID==windowId) {
            const auto old=state.selection();
            const auto oldPage=state.page();
            const auto oldValues=valuesOnPage();
            const auto choice=state.key(event.key.scancode,event.key.repeat);
            if (choice!=PortMenuChoice::None) { result=choice;return false; }
            selectionChanged(oldPage,old,oldValues);
            passwordInput.set(state.page()==PortMenuPage::Password && !state.passwordSubmitted());
        } else if (event.type==SDL_EVENT_TEXT_INPUT && event.text.windowID==windowId) {
            state.typePassword(event.text.text);
        } else if (event.type==SDL_EVENT_MOUSE_MOTION && event.motion.windowID==windowId) {
            if (SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
                const auto oldPage=state.page();
                const auto oldSelection=state.selection();
                const auto oldValues=valuesOnPage();
                if (state.pointerMove(event.motion.x,event.motion.y))
                    selectionChanged(oldPage,oldSelection,oldValues);
            }
        } else if (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN &&
                   event.button.windowID==windowId && event.button.button==SDL_BUTTON_LEFT) {
            if (SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
                const auto old=state.selection();
                const auto oldPage=state.page();
                const auto oldValues=valuesOnPage();
                const auto choice=state.pointerClick(event.button.x,event.button.y);
                selectionChanged(oldPage,old,oldValues);
                if (choice!=PortMenuChoice::None) { result=choice;return false; }
                passwordInput.set(state.page()==PortMenuPage::Password && !state.passwordSubmitted());
            }
        }
        // The Windows renderer switch can replace the window mid-batch.
        clock.rebindWindow(SDL_GetWindowID(window));
        return rendererReady;
    };
    const auto advance=[&](Uint64 elapsed,Uint64 now) {
        if (state.passwordSubmitted()) {
            if (!responseStarted) responseStarted=now;
            // Approximate the DOS hold of 140 VGA retraces at 70 Hz.
            if (now-*responseStarted>=2000000000ull) {
                if (const auto* checkpoint=state.finishPasswordResponse())
                    result={PortMenuChoice::Continue,checkpoint};
                responseStarted.reset();
            }
        }
        seconds+=std::min(double(elapsed)*1e-9,.06);
    };
    vortex::input::ModalTiming timing;
    timing.focus=vortex::input::FocusTiming::sampled;
    timing.delayMs=16;
    timing.advancePaused=true; // Password confirmation runs on wall time.
    timing.drawLast=false;
    const auto status=clock.play(timing,[&]{ return result.choice!=PortMenuChoice::None; },
        handle,advance,[&] {
            return renderPortMenu(renderer,font.get(),state,seconds,seconds-selectionChangedAt,effectSeed,selectionSeed);
        },[](bool){});
    if (status==vortex::input::PumpStatus::quit) return PortMenuChoice::Exit;
    if (status==vortex::input::PumpStatus::failed) {
        SDL_Log("Port menu rendering failed: %s",SDL_GetError());
        return PortMenuChoice::Error;
    }
    return rendererReady ? result : PortMenuResult{PortMenuChoice::Error};
}
