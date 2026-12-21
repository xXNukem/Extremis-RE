#include "extremis/diagnostics/shot_trace.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"
#include "app_session.h"
#include "app/diagnostics/map_view.h"
#include "app/session/shuttle_session.h"
#include "extremis/cinematics/level22_communication.h"
#include "extremis/render/first_person/presentation/first_person_view.h"

#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/channel_fade.h>
#include <vortex/platform/sdl_presentation.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

#ifdef EXTREMIS_DEBUG_MENU
#include "../diagnostics/gameplay_fps.h"
#include "app/diagnostics/debug_menu.h"
#include "platform/sdl/video/frame_profiler.h"
#endif

#include <SDL3/SDL_render.h>
#include <algorithm>

namespace {
bool drawLocalizedDebugText(SDL_Renderer* renderer,std::string_view text,float centerX,float y)
{
    const auto run=localization::letters(text,8);
    return run.visit(centerX-.5f*run.width(),y,1,0,[&](const auto& decoded,float x,float top) {
        const char str[]{char(decoded.base),0};
        if(!SDL_RenderDebugText(renderer,x,top,str)) return false;
        if(decoded.mark && decoded.mark!='i') {
            const float m=x+4.f;
            if(decoded.mark=='c') return SDL_RenderLine(renderer,m,top+8.f,m-1.f,top+9.f);
            return SDL_RenderLine(renderer,m-1.f,top-1.f,m+1.f,top-2.f);
        }
        return true;
    });
}
bool drawContinuationNotice(SDL_Renderer* renderer, const continuation::Checkpoint& checkpoint)
{
    SDL_Rect area{};
    if (!SDL_GetRenderViewport(renderer,&area)) return false;
    const float scale=std::max(1.f,float(area.w)/320.f);
    return vortex::presentation::drawScaled(renderer,scale,scale,[&] {
        const float x=area.w/(2.f*scale), y=area.h/(2.f*scale);
        const SDL_FRect panel{x-96,y-27,192,54};
        return SDL_SetRenderDrawColor(renderer,8,17,13,255) &&
            SDL_RenderFillRect(renderer,&panel) &&
            SDL_SetRenderDrawColor(renderer,159,233,117,255) &&
            SDL_RenderRect(renderer,&panel) &&
            drawLocalizedDebugText(renderer,localization::byId("password.quick_code",localization::current()),x,y-18) &&
            SDL_RenderDebugText(renderer,x-32,y-4,checkpoint.code.data()) &&
            drawLocalizedDebugText(renderer,localization::byId("password.press_any_key",localization::current()),x,y+12);
    },vortex::presentation::ScaleMode::relative);
}
}

namespace app {
bool AppSession::presentFrame(SDL_Renderer* renderer, FirstPersonRenderer& firstPerson,
    const hud::State& hudState, const enemies::System* activeEnemies,
    bool show3D, bool showPolygons, bool modalBlocked, extremis::PaletteTint tint
#ifdef EXTREMIS_DEBUG_MENU
    , DebugMenu& debugMenu, double gameplayFps, platform::sdl::video_profiling::FrameProfiler& profiler
#endif
)
{
    firstPerson.exposure = trial_ && !trial_->input.exposure.pixels().empty() && data &&
        data->level.zoneIndex == trial_->input.ordinal ? &trial_->input.exposure : nullptr;
    auto renderCamera=camera;
    if (renderCamera && !modalBlocked && bombFrame.shock) {
        renderCamera->x += bombFrame.shakeX;
        renderCamera->y += bombFrame.shakeY;
        renderCamera->postureHeight = std::clamp(renderCamera->postureHeight + bombFrame.shakeHeight,100.,165.);
    }
    if (bombFrame.white) tint = {bombFrame.white,{63,63,63},tint.optics,tint.blackout};
    const auto shuttleDoorFade=[&]() {
        const auto amount=data && camera && show3D && !modalBlocked ?
            (shuttle::doorFade(data->level,camera->sector.value_or(~0u)) +
             communication::doorFade(data->level,camera->sector.value_or(~0u))):0;
        if(!amount) return true;
        if(firstPerson.hasResidentFrame()) return firstPerson.drawResidentEntry({},amount);
        auto faded=firstPerson.frame();
        const auto tables=vortex::makeChannelTables(vortex::ChannelTransfer::brightness(100-amount));
        vortex::applyChannelTables(faded.data(),faded.data(),faded.size(),tables,true);
        return firstPerson.drawFrame(faded);
    };
    const auto drawScene = [&] {
        if (!data) return true;
        if (!show3D || !renderCamera)
            return drawMap(renderer, data->level, showPolygons, camera ? &*camera : nullptr);
        return firstPerson.draw(
            data->level, *renderCamera, texturePreview.selectedTexture(), texturePreview.materials(),
            &levelDoors, planeAppearance.materials(), spriteScene ? &*spriteScene : nullptr,
            originalHud ? &*originalHud : nullptr, hudState,
            interactionRenderer ? &*interactionRenderer : nullptr, items.interfaceState(),
            weaponGraphicsReady ? &weaponFire.scene() : nullptr,
            activeEnemies ? &activeEnemies->scene() : nullptr,
            activeEnemies ? &activeEnemies->effects().objects() : nullptr,
            originalMap ? &*originalMap : nullptr, mapSession.state(),
            modalBlocked ? extremis::PaletteTint{0,{},false,tint.blackout} : tint,
            bombScene.objects.empty() ? nullptr : &bombScene,
            activeEnemies ? &activeEnemies->goreDecals() : nullptr,
            activeEnemies ? &activeEnemies->goreVisuals() : nullptr);
    };
    const auto record = [&] {
        if (!drawScene() || !shuttleDoorFade()) return false;
#ifdef EXTREMIS_DEBUG_MENU
        if (!debugMenu.draw(renderer, data ? data->level.zoneIndex : 0, firstPerson.simplifiedNames())) return false;
        const auto* panel = items.interfaceState();
        if (data && show3D && camera && !debugMenu.open() && !mapSession.state() &&
            !(panel && panel->consumable) &&
            !diagnostics::drawGameplayFps(renderer, gameplayFps, profiler.snapshot()))
            return false;
#endif
        if (trial_ && trial_->capture) {
            auto* image=SDL_RenderReadPixels(renderer,nullptr);
            if (!image) return false;
            const auto ok=SDL_SaveBMP(image,(trial_->directory/"frame.bmp").u8string().c_str());
            SDL_DestroySurface(image);
            if (!ok) return false;
        }
        if (pendingDisclosure && !drawContinuationNotice(renderer, *pendingDisclosure)) return false;
        extremis::shot_trace::event("render", "view3d=%d modal=%d flash=%d barrel=%u sprites=%zu", show3D, modalBlocked,
                        hudState.firing,hudState.barrelPhase,
                        weaponFire.scene().objects.size());
        return true;
    };
    return vortex::presentation::presentFrame(renderer,record,SDL_Color{0,0,0,255},
        [&](bool presented, [[maybe_unused]] std::uint64_t durationNs) {
#ifdef EXTREMIS_DEBUG_MENU
            using namespace platform::sdl::video_profiling;
            FrameProfiler::addSample(&profiler,Present,durationNs);
#endif
            extremis::shot_trace::event("present", "ok=%d", presented);
        });
}
}
