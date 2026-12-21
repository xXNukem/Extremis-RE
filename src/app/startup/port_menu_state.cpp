#include "app/startup/port_menu_state.h"

#include "extremis/render/first_person/presentation/view_scale.h"
#include "extremis/gameplay/player/continuation.h"
#include "port_menu_layout.h"

#include <vortex/input/pointer.h>
#include <vortex/platform/sdl_presentation.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_log.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using app::menu_detail::menuLeft;
using app::menu_detail::menuRight;
using app::menu_detail::rowHeight;
using app::menu_detail::rowTop;
using app::menu_detail::submenuLeft;
using app::menu_detail::submenuRight;

constexpr std::array<std::string_view, 5> mainLabels{{
    "pause.back_to_game", "menu.new_game", "menu.load_game", "menu.options", "menu.exit"
}};
// The startup menu omits Resume. Both menus use the same remaining actions.
constexpr unsigned mainRow(unsigned row, bool inGame) { return inGame ? row : row + 1; }

struct OptionPage { std::string_view title; PortMenuPage page; };
constexpr std::array<OptionPage, 6> options{{
    {"options.video", PortMenuPage::Video}, {"options.audio", PortMenuPage::Audio},
    {"options.controls", PortMenuPage::Controls}, {"options.language", PortMenuPage::Language},
    {"options.gameplay", PortMenuPage::Gameplay}, {"options.graphics", PortMenuPage::Graphics}
}};
constexpr std::array<std::string_view,4> aspectValues{{"4:3","16:9","21:9","AUTO"}};
constexpr unsigned automaticAspect = unsigned(aspectValues.size() - 1);
constexpr std::array<std::string_view,3> languageLabels{{"ENGLISH","ESPAÑOL","FRANÇAIS"}};
constexpr std::array<UserLanguage,3> languageValues{{UserLanguage::English,UserLanguage::Spanish,UserLanguage::French}};

// The reported display ratio is informational. AUTO uses the monitor's
// measured dimensions, rather than assuming that every screen is 16:9.
const char* detectedAspect(int w,int h)
{
    if (w<=0 || h<=0) return "UNKNOWN";
    const double ratio=double(w)/double(h);
    if (std::abs(ratio-4.0/3.0)<.045) return "4:3";
    if (std::abs(ratio-3.0/2.0)<.025) return "3:2";
    if (std::abs(ratio-16.0/10.0)<.045) return "16:10";
    if (std::abs(ratio-16.0/9.0)<.045) return "16:9";
    if (std::abs(ratio-21.0/9.0)<.060) return "21:9";
    if (std::abs(ratio-32.0/9.0)<.080) return "32:9";
    return "CUSTOM";
}

} // namespace

void PortMenuState::setDisplaySize(int width,int height)
{
    if(width>0 && height>0) { monitorWidth_=width; monitorHeight_=height; }
}

void PortMenuState::setVideoChoices(unsigned aspect,unsigned resolution)
{
    settings_.render.preferences.aspectChoice = std::min(aspect, automaticAspect);
    resolution_=std::min(resolution,unsigned(videoModes_.size()));
}

void PortMenuState::setAvailableVideoModes(std::vector<PortVideoMode> modes)
{
    videoModes_=std::move(modes);
    if(resolution_>videoModes_.size()) resolution_=automaticResolution;
}

void PortMenuState::restoreResolution()
{
    resolution_ = automaticResolution;
    const auto& mode = settings_.render.mode;
    for (unsigned i = 0; i < videoModes_.size(); ++i) {
        if (mode.nativeMax ? videoModes_[i].nativeMax :
            videoModes_[i].dosPreset && videoModes_[i].height / 200 == mode.renderScale) {
            resolution_ = i + 1;
            break;
        }
    }
}

const PortVideoMode* PortMenuState::selectedVideoMode() const
{
    return resolution_>0 && resolution_<=videoModes_.size()
        ? &videoModes_[resolution_-1] : nullptr;
}

void PortMenuState::setAppliedVideoSize(int physicalWidth,int physicalHeight)
{
    if(physicalWidth>0 && physicalHeight>0) {
        appliedWidth_=physicalWidth;
        appliedHeight_=physicalHeight;
    }
}

std::pair<int,int> PortMenuState::videoDimensions() const
{
    const auto size=selectedRenderMode().requestedSize;
    return {size.width,size.height};
}

VideoRenderMode PortMenuState::selectedRenderMode() const
{
    const auto* mode=selectedVideoMode();
    const bool nativeMax=mode && mode->nativeMax;
    const auto [width,height]=mode ? vortex::DisplayExtent{mode->width,mode->height}.physical(mode->density)
                                   : vortex::DisplayExtent{320,200};
    VideoRenderMode output{nativeMax ? 1 : std::max(1,height/200),
                           nativeMax,nativeMax ? width : 0,nativeMax ? height : 0,{width,height}};
    if (appliedWidth_>0 && appliedHeight_>0 && (!mode || nativeMax || mode->dosPreset)) {
        output.requestedSize=extremis::composedViewSize(appliedWidth_,appliedHeight_,
            {settings_.render.preferences,output});
    } else if (mode && mode->dosPreset) {
        const double aspect = extremis::selectedAspect(settings_.render.preferences.aspectChoice, monitorWidth_, monitorHeight_);
        output.requestedSize.width=extremis::dosViewWidth(aspect)*output.renderScale;
    }
    return output;
}

unsigned PortMenuState::rowCount() const
{
    switch(page_) {
    case PortMenuPage::Main: return unsigned(mainLabels.size()) - (inGame_ ? 0u : 1u);
    case PortMenuPage::Options: return unsigned(options.size()) + 1;
    case PortMenuPage::Video: return 6;
    case PortMenuPage::Graphics: return 5;
    case PortMenuPage::Audio: case PortMenuPage::Controls: return 2;
    case PortMenuPage::Gameplay: return 5;
    case PortMenuPage::Language: return 4;
    case PortMenuPage::Password: return 3;
    }
    return 4;
}

const char* PortMenuState::pageTitle() const
{
    if (page_ == PortMenuPage::Options) return localization::byId("menu.options", language()).data();
    if (page_ == PortMenuPage::Password) return localization::byId("password.heading", language()).data();
    for (const auto& option : options) {
        if (option.page == page_) return localization::byId(option.title, language()).data();
    }
    return "";
}

std::string PortMenuState::videoLabel(unsigned row) const
{
    const auto text = [&](std::string_view id) { return std::string(localization::byId(id, language())); };
    switch (row) {
    case 0: {
        const auto aspect = aspectChoice();
        auto label = text("options.aspect_ratio") + " : " + std::string(aspectValues[aspect]);
        if (aspect == automaticAspect)
            label += " (" + std::string(detectedAspect(monitorWidth_, monitorHeight_)) + ")";
        return label;
    }
    case 1: {
        const auto [width, height] = videoDimensions();
        auto label = text("options.resolution") + " : " + std::to_string(width) + " X " + std::to_string(height);
        if (resolution_ == automaticResolution) label += " (ORIGINAL)";
        else if (const auto* mode = selectedVideoMode(); mode && mode->nativeMax) label += " (MAX)";
        return label;
    }
    case 2: {
        using platform::sdl::RenderBackend;
        const auto prefix = text("options.renderer") + " : ";
        if (settings_.backend == RenderBackend::CPU) return prefix + "VORTEX CPU";
        if (settings_.backend == RenderBackend::GPU) return prefix + "VORTEX GPU";
        return prefix + text("options.automatic");
    }
    case 3:
        if (!vsyncInterval_) return "VSYNC : " + text("options.unavailable");
        return "VSYNC : " + text(*vsyncInterval_ == SDL_RENDERER_VSYNC_DISABLED ? "options.off" : "options.on");
    case 4:
        return text("options.field_of_view") + " : " + std::to_string(settings_.render.preferences.fovDegrees);
    default: return {};
    }
}

std::string PortMenuState::label(unsigned row) const
{
    const unsigned count = rowCount();
    if (row >= count) return {};
    const auto text = [&](std::string_view id) { return std::string(localization::byId(id, language())); };
    const auto toggle = [&](std::string_view id, bool enabled) {
        return text(id) + " : " + text(enabled ? "options.on" : "options.off");
    };
    if (page_ != PortMenuPage::Main && row == count - 1) return text("options.back");

    switch (page_) {
    case PortMenuPage::Main: return text(mainLabels[mainRow(row, inGame_)]);
    case PortMenuPage::Options: return text(options[row].title);
    case PortMenuPage::Video: return videoLabel(row);
    case PortMenuPage::Graphics: {
        const auto& video = settings_.render.preferences;
        if (row == 0) return toggle("options.fisheye", video.fisheyeEnabled);
        if (row == 1) return toggle("options.floor_ceiling", video.floorAndCeiling);
        if (row == 2) {
            const auto mode = video.lighting;
            return text("options.lighting") + " : " + (mode == LightingMode::Vortex ? "VORTEX" :
                text(mode == LightingMode::Original ? "options.lighting_original" : "options.lighting_off"));
        }
        return toggle("options.enhanced_gore", video.enhancedGore);
    }
    case PortMenuPage::Gameplay:
        if (row == 0) return toggle("options.ignore_locker_codes", settings_.ignoreLockerCodes);
        if (row == 1) return toggle("options.multiple_weapon_slots", settings_.enableMultipleWeaponSlots);
        if (row == 2) return toggle("options.enhanced_map", settings_.enhancedMap);
        return toggle("options.simplified_names", settings_.simplifiedNames);
    case PortMenuPage::Audio:
        return text("options.master_volume") + " : " + std::to_string(settings_.masterVolume);
    case PortMenuPage::Controls:
        return text("options.control_scheme") + " : " + text(settings_.classicControls ? "options.classic" : "options.modern");
    case PortMenuPage::Password:
        if (row == 0) return password_ + std::string(continuation::codeLength - password_.size(), '.');
        if (!passwordSubmitted_) return text("password.enter_confirm");
        return text(checkpoint_ ? "password.accepted" : "password.refused");
    case PortMenuPage::Language: {
        std::string name(languageLabels[row]);
        if (languageValues[row] == language()) name += " - " + text("options.selected");
        return name;
    }
    }
    return {};
}

void PortMenuState::back()
{
    if (page_ == PortMenuPage::Password) {
        password_.clear();
        checkpoint_ = nullptr;
        page_ = PortMenuPage::Main;
    } else {
        page_ = page_ == PortMenuPage::Options ? PortMenuPage::Main : PortMenuPage::Options;
    }
    selection_ = 0;
}

void PortMenuState::changeValue(int delta)
{
    auto& video = settings_.render.preferences;
    switch(page_) {
    case PortMenuPage::Video:
        switch(selection_) {
        case 0: {
            constexpr int choices = int(aspectValues.size());
            video.aspectChoice = unsigned((int(aspectChoice()) + delta + choices) % choices);
            break;
        }
        case 1: {
            const int choices=int(videoModes_.size())+1;
            resolution_=unsigned((int(resolution_)+delta+choices)%choices);
            break;
        }
        case 2:
            settings_.backend=static_cast<platform::sdl::RenderBackend>((int(settings_.backend)+delta+3)%3);
            break;
        case 3:
            refreshVSync();
            if (vsyncInterval_) {
                const int requested = *vsyncInterval_ == SDL_RENDERER_VSYNC_DISABLED
                    ? 1 : SDL_RENDERER_VSYNC_DISABLED;
                const auto change=vortex::presentation::changeSync(renderer_,requested);
                if (!change.applied) SDL_Log("VIDEO: VSync switch failed: %s", SDL_GetError());
                vsyncInterval_=change.interval;
                vsyncChangeFailed_=!change.verified();
                if (!vsyncChangeFailed_) settings_.vsync = requested != SDL_RENDERER_VSYNC_DISABLED;
            }
            break;
        case 4: {
            const int next=int(video.fovDegrees)+delta*int(VideoPreferences::fovStep);
            video.fovDegrees=unsigned(next>int(VideoPreferences::maxFov)?VideoPreferences::minFov:
                next<int(VideoPreferences::minFov)?VideoPreferences::maxFov:next);
            break;
        }
        }
        break;
    case PortMenuPage::Graphics:
        switch(selection_) {
        case 0: video.fisheyeEnabled=!video.fisheyeEnabled; break;
        case 1: video.floorAndCeiling=!video.floorAndCeiling; break;
        case 2: video.lighting = static_cast<LightingMode>((int(video.lighting) + delta + 3) % 3); break;
        case 3: video.enhancedGore=!video.enhancedGore; break;
        }
        break;
    case PortMenuPage::Audio:
        if(selection_==0) settings_.masterVolume=unsigned(std::clamp(int(settings_.masterVolume)+delta*10,0,100));
        break;
    case PortMenuPage::Controls:
        if(selection_==0) settings_.classicControls=!settings_.classicControls;
        break;
    case PortMenuPage::Gameplay:
        if(selection_==0) settings_.ignoreLockerCodes=!settings_.ignoreLockerCodes;
        else if(selection_==1) settings_.enableMultipleWeaponSlots=!settings_.enableMultipleWeaponSlots;
        else if(selection_==2) settings_.enhancedMap=!settings_.enhancedMap;
        else if(selection_==3) settings_.simplifiedNames=!settings_.simplifiedNames;
        break;
    case PortMenuPage::Language:
        if (selection_<3) settings_.language=languageValues[selection_];
        break;
    default: break;
    }
}

PortMenuChoice PortMenuState::activate()
{
    if (page_ == PortMenuPage::Main) {
        switch (mainRow(selection_, inGame_)) {
        case 0: return PortMenuChoice::Resume;
        case 1: return PortMenuChoice::NewGame;
        case 2:
            password_.clear();
            passwordSubmitted_ = false;
            checkpoint_ = nullptr;
            page_ = PortMenuPage::Password;
            break;
        case 3: page_ = PortMenuPage::Options; break;
        case 4: return PortMenuChoice::Exit;
        }
        selection_ = 0;
    } else if (selection_ == rowCount() - 1) {
        if (!passwordSubmitted_) back();
    } else if (page_ == PortMenuPage::Options) {
        page_ = options[selection_].page;
        selection_ = 0;
        if (page_ == PortMenuPage::Video) {
            vsyncChangeFailed_ = false;
            refreshVSync();
        }
    } else if (page_ != PortMenuPage::Password) {
        changeValue(1);
    }
    return PortMenuChoice::None;
}

int PortMenuState::hitTest(float x, float y) const
{
    const bool submenu = page_ != PortMenuPage::Main;
    const unsigned count = rowCount();
    const float left = submenu ? submenuLeft : menuLeft;
    const float right = submenu ? submenuRight : menuRight;
    const auto hit = vortex::input::firstRegion({x, y}, count, [&](std::size_t i) {
        const float top = rowTop(unsigned(i), count, submenu);
        return vortex::BoxBounds{{left, top}, {right, top + rowHeight}};
    }, vortex::BoxBoundary::closed, vortex::BoxBoundary::halfOpen);
    // Only Back is a pointer target on the code entry page.
    if (!hit || (page_ == PortMenuPage::Password && *hit != count - 1)) return -1;
    return int(*hit);
}

bool PortMenuState::pointerMove(float x, float y)
{
    const int hit = hitTest(x, y);
    if (hit < 0 || unsigned(hit) == selection_) return false;
    selection_ = unsigned(hit);
    return true;
}

PortMenuChoice PortMenuState::pointerClick(float x, float y)
{
    const int hit = hitTest(x, y);
    if (hit < 0) return PortMenuChoice::None;
    selection_ = unsigned(hit);
    return activate();
}

PortMenuChoice PortMenuState::key(SDL_Scancode pressed,bool repeated)
{
    if (repeated) return PortMenuChoice::None;
    const bool enter = pressed == SDL_SCANCODE_RETURN || pressed == SDL_SCANCODE_KP_ENTER;
    if (page_==PortMenuPage::Password) {
        if (passwordSubmitted_) return PortMenuChoice::None;
        if (pressed==SDL_SCANCODE_ESCAPE) {
            back();
            return PortMenuChoice::None;
        }
        if (pressed==SDL_SCANCODE_UP || pressed==SDL_SCANCODE_DOWN) {
            selection_=selection_==2 ? 0u : 2u;
            return PortMenuChoice::None;
        }
        if (selection_ == 2 && enter) return activate();
        if (pressed==SDL_SCANCODE_BACKSPACE && !password_.empty()) password_.pop_back();
        if (enter && password_.size() == continuation::codeLength) {
            checkpoint_=continuation::find(password_);
            passwordSubmitted_=true;
        }
        return PortMenuChoice::None;
    }
    if (pressed==SDL_SCANCODE_ESCAPE || pressed==SDL_SCANCODE_BACKSPACE) {
        if (page_!=PortMenuPage::Main) {back(); return PortMenuChoice::None;}
        if(pressed==SDL_SCANCODE_ESCAPE && inGame_) return PortMenuChoice::Resume;
        return PortMenuChoice::None;
    }
    if (pressed==SDL_SCANCODE_UP || pressed==SDL_SCANCODE_W)
        selection_=(selection_+rowCount()-1)%rowCount();
    else if (pressed==SDL_SCANCODE_DOWN || pressed==SDL_SCANCODE_S)
        selection_=(selection_+1)%rowCount();
    else if (pressed==SDL_SCANCODE_LEFT || pressed==SDL_SCANCODE_A)
        changeValue(-1);
    else if (pressed==SDL_SCANCODE_RIGHT || pressed==SDL_SCANCODE_D)
        changeValue(1);
    else if (enter || pressed == SDL_SCANCODE_SPACE || pressed == SDL_SCANCODE_E)
        return activate();
    return PortMenuChoice::None;
}

void PortMenuState::typePassword(std::string_view text)
{
    if (page_!=PortMenuPage::Password || passwordSubmitted_) return;
    for (char c:text) {
        if (password_.size() == continuation::codeLength) break;
        if (const char normalized=continuation::normalize(c)) {
            password_+=normalized;
            selection_=0; // Typing always focuses the password, not Back.
        }
    }
}

const continuation::Checkpoint* PortMenuState::finishPasswordResponse()
{
    if (!passwordSubmitted_) return nullptr;
    passwordSubmitted_=false;
    page_=PortMenuPage::Main;
    selection_=0;
    return std::exchange(checkpoint_,nullptr);
}

unsigned PortMenuState::selection() const
{
    return selection_;
}

PortMenuPage PortMenuState::page() const
{
    return page_;
}

unsigned PortMenuState::availableModeCount() const
{
    return unsigned(videoModes_.size());
}

void PortMenuState::setVideoModeAvailable(bool available)
{
    videoModeAvailable_ = available;
}

bool PortMenuState::videoModeAvailable() const
{
    return videoModeAvailable_;
}

unsigned PortMenuState::aspectChoice() const
{
    // UserSettings is borrowed and can change after the menu was opened.
    return std::min(settings_.render.preferences.aspectChoice, automaticAspect);
}

unsigned PortMenuState::resolutionChoice() const
{
    return resolution_;
}

bool PortMenuState::fisheyeEnabled() const
{
    return settings_.render.preferences.fisheyeEnabled;
}

void PortMenuState::refreshVSync()
{
    vsyncInterval_=vortex::presentation::syncInterval(renderer_);
}

PortMenuState::PortMenuState(bool inGame, UserSettings& settings, SDL_Renderer* renderer)
    : inGame_(inGame), settings_(settings), renderer_(renderer)
{}

namespace app::menu_detail {

float rowTop(unsigned row,unsigned count,bool submenu)
{
    if (submenu && count==7) return 87.f+float(row)*38.f;
    if (submenu)
        return submenuFirstRow+(5.f-float(count))*submenuRowSpacing*.5f+
               float(row)*submenuRowSpacing;
    return firstRow+(4.f-float(count))*rowSpacing*.5f+float(row)*rowSpacing;
}

} // namespace app::menu_detail
