#include <vortex/core/graphics/channel_fade.h>
#include <vortex/input/sdl_input.h>
#include <vortex/core/timeline.h>
#include "extremis/resources/executable_text.h"
#include <vortex/core/graphics/indexed_material.h>
#include <vortex/core/graphics/indexed_blit.h>
#include <vortex/platform/sdl_presentation.h>
#include <string_view>
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "app/session/shuttle_session.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/cinematic_text.h"
#include "extremis/cinematics/playback_result.h"
#include "extremis/resources/anm_format.h"
#include "extremis/resources/spr_format.h"
#include <SDL3/SDL.h>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace shuttle {
namespace {
struct ResetKeyboard {
    ~ResetKeyboard() { vortex::input::resetKeyboard(); }
};
}
StartupCreditsResult prompt(SDL_Window* window,SDL_Renderer* renderer,const std::filesystem::path& directory,
                            Session& session,const player::Inventory& inventory,const ItemSession& items) {
    try {
        ResetKeyboard reset;
        vortex::presentation::RenderState restore(renderer);
        const auto hangar=anm_format::loadVga(directory/"NAV_HANG.VGA");
        const auto interior=anm_format::loadVga(directory/"NAV_INTE.VGA");
        const auto instruments=spr_format::load(directory/"NAV_INS2.SPR");
        const auto font=spr_format::load(directory/"CON_VUET.SPR");
        if(instruments.size()<89 || font.size()<69 || hangar.frames.empty() || interior.frames.empty())
            throw std::runtime_error("Incomplete boarding resources");
        std::array<std::string,6> text;
        const unsigned offsets[]{0x22d71,0x22d98,0x22d9c,0x22da0,0x22dc2,0x22dfb};
        std::ifstream exe(directory.parent_path()/"EXTREMIS.EXE",std::ios::binary);
        for(unsigned i=0;i<6;++i) {
            exe.seekg(offsets[i]);
            text[i]=extremis::resources::readTerminatedText(exe,127);
        }
        vortex::presentation::FrameTarget output;
        if(!output.prepareLogical(renderer,320,200)) throw std::runtime_error(SDL_GetError());
        std::vector<std::uint8_t> canvas;
        std::vector<std::uint32_t> pixels(64000);
        const auto image=[&](const spr_format::Image& s,int x,int y) {
            vortex::blitIndexed(s.indices.data(),s.width,s.height,s.width,{0,0,s.width,s.height},
                                canvas.data(),320,200,320,{x,y,s.width,s.height},0);
        };
        const auto translatedLabel=[&](std::string_view id,const std::string& original,int y) {
            const auto localized=localization::cinematicById(id,localization::current());
            if(localized.empty()) {
                const auto run=localization::nativeRun(font,original,localization::movieGlyph);
                vortex::TextCanvas<std::uint8_t>{canvas.data(),320,200,320}.draw(run,{run.centered(320,false),y});
                return;
            }
            const auto run=localization::movieRun(font,localized,localization::movieGlyph,false);
            localization::drawIndexed(canvas,font,localized,unsigned(original.size()),unsigned(original.size()),
                run.centered(320),y,320,y+11,11,localization::movieGlyph);
        };
        bool yes=true;
        // Require release across modal boundaries, including two queued confirmations.
        using vortex::input::ReleaseGate;
        ReleaseGate confirmation({SDL_SCANCODE_E,SDL_SCANCODE_SPACE},ReleaseGate::Mode::eachPress);
        vortex::FrameRamp fade{0,100,2};
        vortex::FixedFrameClock retrace;
        vortex::LoopClock blink{160,1,0};
        Step displayed=session.step();
        const auto id=SDL_GetWindowID(window);
        vortex::input::WindowClock clock(id,SDL_GetKeyboardFocus()==window,SDL_GetTicksNS());
        bool finished=false,confirm=false;
        vortex::input::ModalTiming timing;
        timing.focus=vortex::input::FocusTiming::sampled;
        timing.advancePaused=true;
        timing.drawLast=false;
        const auto handle=[&](const SDL_Event& e) {
            const bool accepted=confirmation.handle(e,id);
            if (e.type!=SDL_EVENT_KEY_DOWN || e.key.windowID!=id || e.key.repeat ||
                !clock.active() || fade.active()) return true;
            if (accepted) confirm=true;
            const auto k=e.key.scancode;
            if (k==SDL_SCANCODE_W || k==SDL_SCANCODE_UP) yes=true;
            if (k==SDL_SCANCODE_S || k==SDL_SCANCODE_DOWN) yes=false;
            return true;
        };
        const auto advance=[&](double dt) {
            blink.advance(dt*160);
            if (confirm) {
                confirm=false;
                session.answer(yes,inventory,items);
                if (session.step()==Step::Flight) { finished=true;return; }
                if(session.step()==Step::MissingCard || session.step()==Step::Securities) displayed=session.step();
                else fade.to(0,2,true);
            }
            fade.advance(retrace.take(dt*70,1),[&](unsigned endpoint) {
                if (endpoint) return;
                if(session.step()!=Step::Start) { finished=true;return; }
                displayed=Step::Start;
                yes=true;
                blink={160,1,0};
                fade.to(100,2);
            });
        };
        const auto present=[&] {
            const auto& background=displayed==Step::Boarding?hangar:interior;
            canvas=background.frames[0];
            if(displayed!=Step::Boarding) image(instruments[88],0,39);
            if(displayed==Step::MissingCard || displayed==Step::Securities) translatedLabel(displayed==Step::MissingCard?"shuttle.prompt.03":"shuttle.prompt.04",text[displayed==Step::MissingCard?4:5],20);
            else {
                translatedLabel(displayed==Step::Boarding?"shuttle.prompt.01":"shuttle.prompt.02",text[displayed==Step::Boarding?0:3],20);
                if(!yes || blink.frame()<80) translatedLabel("comm.yes",text[1],30);
                if(yes || blink.frame()<80) translatedLabel("comm.no",text[2],40);
            }
            vortex::IndexedMaterial{canvas.data(),320,200,background.palette.data()}.writeChannels(
                pixels.data(),320,vortex::ChannelTransfer::brightness(fade.value()));
            return output.present(&pixels);
        };
        const auto result=clock.play(timing,[&]{return finished;},handle,advance,present,[](bool){});
        if (result==vortex::input::PumpStatus::quit) return StartupCreditsResult::Quit;
        if (result==vortex::input::PumpStatus::failed) throw std::runtime_error(SDL_GetError());
        return StartupCreditsResult::Continue;
    } catch(const std::exception& error) {
        SDL_Log("Shuttle boarding failed: %s",error.what());return StartupCreditsResult::Error;
    }
}
}
