#include "language_fixture.h"
#include "test_check.h"
#include "test_sdl.h"
#include "extremis/render/first_person/camera/camera_start.h"
#include "extremis/ui/original_hud.h"
#include "extremis/ui/original_interactions.h"
#include "extremis/ui/frame_composition.h"
#include "extremis/ui/localization.h"
#include "extremis/render/first_person/presentation/view_scale.h"
#include "extremis/gameplay/player/weapon_definitions.h"
#include "extremis/gameplay/player/weapon_fire.h"
#include "extremis/gameplay/enemies/enemy_system.h"
#include "extremis/render/first_person/presentation/first_person_view.h"
#include "extremis/render/first_person/sprites/sprite_scene.h"
#include "extremis/gameplay/player/player_vitals.h"

#include <SDL3/SDL.h>
#include <vortex/core/graphics/indexed_palette.h>
#include <vortex/platform/sdl_presentation.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {
using extremis_test::check;

hud::Resources fixture()
{
    hud::Resources r{};
    constexpr int sizes[][2] = {
        {1,150},{320,50},{60,10},{60,10},{46,29},{46,29},{46,29},
        {46,29},{46,29},{46,29},{46,29},{46,29},{46,29},
        {5,5},{3,3},{1,1},{43,10},{43,10},{43,10},{31,41},
        {9,19},{9,19},{11,21},{11,21},{11,15},{13,9}};
    for (int i = 0; i < 86; ++i) {
        const int w = i < 26 ? sizes[i][0] : i < 36 ? 3 : 5;
        const int h = i < 26 ? sizes[i][1] : i < 36 ? 6 : 10;
        r.casque.push_back({w,h,0,0,std::vector<std::uint8_t>(w*h,std::uint8_t(i+1))});
    }
    for (int i=13;i<=15;++i)
        r.casque[i].anchorX=r.casque[i].anchorY=r.casque[i].width/2;
    for (int i = 0; i < 256; ++i) r.palette[i] = {std::uint8_t(i),0,0};
    r.casque[36] = {18,38,0,0,std::vector<std::uint8_t>(18*38,37)};
    r.casque[37] = {7,10,0,0,std::vector<std::uint8_t>(7*10,38)};
    r.casque[38] = {5,17,0,0,std::vector<std::uint8_t>(5*17,39)};
    r.casque[39] = {15,19,0,0,std::vector<std::uint8_t>(15*19,40)};
    r.casque[39].indices[0] = 0;
    for (int i = 0; i < 6; ++i)
        r.weaponIcons[i] = {57,30,0,0,std::vector<std::uint8_t>(57*30,std::uint8_t(100+i))};
    constexpr int views[6][2]{{25,28},{33,37},{26,34},{27,50},{46,33},{25,47}};
    for (unsigned i=0;i<6;++i)
        r.weaponViews[i]={views[i][0],views[i][1],0,0,
            std::vector<std::uint8_t>(views[i][0]*views[i][1],std::uint8_t(110+i))};
    constexpr int effects[6][4]{{14,11,21,21},{13,12,21,21},{13,13,27,27},
        {14,21,21,21},{28,18,37,37},{15,25,25,24}};
    for (unsigned id=0;id<6;++id) for(unsigned i=0;i<2;++i) {
        const int w=effects[id][i*2], h=effects[id][i*2+1];
        r.weaponEffects[id][i]={w,h,0,0,std::vector<std::uint8_t>(w*h,std::uint8_t(120+id*2+i))};
    }
    return r;
}

std::uint32_t color(unsigned index) { return (index<<24) | 255; }

void radarComposition()
{
    const hud::Renderer renderer(fixture()); hud::State state;
    state.detector.phase=4; state.detector.count=1; state.detector.contacts[0]={24,188,0};
    std::vector<std::uint32_t> pixels(320*200,0);
    check(renderer.draw(pixels,state),"Detector HUD composition failed");
    check(pixels[186*320+22]==color(14) && pixels[190*320+26]==color(14),
          "Native 5x5 detector marker is not centered on its anchor");
    state.detector.contacts[0]={-1,199,0};
    renderer.draw(pixels,state);
    check(pixels[199*320]==color(14),"Radar clipping lost partially visible marker");
    state.detector.phase.reset(); state.detector.count=10;
    renderer.draw(pixels,state);
    check(pixels[188*320+24]==color(5),"Off radar retained a stale detection");
    state.batteryCharge=144000;
    renderer.draw(pixels,state);
    check(pixels[156*320+222]==color(41),"Idle battery icon differs");
    state.batteryInUse=true; // Optics uses the active icon with no radar contacts.
    renderer.draw(pixels,state);
    check(pixels[156*320+222]==color(42) && pixels[188*320+24]==color(5),
          "Shared battery icon enabled a radar contact");
}
void bombComposition(const hud::Resources& resources)
{
    const hud::Renderer renderer(resources);
    const auto palette = vortex::palette::pack(resources.palette);
    const auto& bomb = resources.casque[39];
    check(bomb.width == 15 && bomb.height == 19 && !bomb.anchorX && !bomb.anchorY, "Unexpected DAM10 record");
    hud::State state;
    state.cards = 3;
    state.injectors = 2;
    state.oxygenBottle = true;
    state.batteryCharge = 72000;
    for (bool powered : {false, true}) {
        state.batteryInUse = powered;
        std::vector<std::uint32_t> frame(320 * 200);
        check(renderer.draw(frame, state), "Cannot draw full equipment");
        const auto without = frame;
        auto expected = without;
        for (int y = 0; y < 19; ++y) {
            for (int x = 0; x < 15; ++x) {
                const auto pixel = (177 + y) * 320 + 224 + x;
                check(without[pixel] == palette[0], "Another equipment icon overlaps DAM10");
                expected[pixel] = palette[bomb.indices[y * 15 + x]];
            }
        }
        state.hasBomb = true;
        check(renderer.draw(frame, state) && frame == expected && expected != without,
              "DAM10 missing or changed another instrument");
        state.hasBomb = false;
        check(renderer.draw(frame, state) && frame == without, "Stale DAM10 after removal");
    }
}

void slimeComposition()
{
    auto resources=fixture();
    for(unsigned i=0;i<16;++i) resources.slime.push_back({5,51,0,0,std::vector<std::uint8_t>(255,200+i)});
    const hud::Renderer renderer(resources); hud::State state;
    std::vector<std::uint32_t> normal(320*200,0x123456ff);
    check(renderer.draw(normal,state),"Reference HUD failed");
    for(unsigned phase=0;phase<30;++phase) {
        state.slimePhase=phase; auto frame=std::vector<std::uint32_t>(320*200,0x123456ff);
        check(renderer.draw(frame,state),"Slime HUD failed");
        check(std::equal(frame.begin()+320*150,frame.end(),normal.begin()+320*150),"Slime touched bottom HUD");
        if(phase==0) check(frame[77*320+7]==color(208),"Original first GOUTTE position/parity differs");
    }
    state.slimePhase=30; auto clean=std::vector<std::uint32_t>(320*200,0x123456ff);
    renderer.draw(clean,state); check(clean==normal,"Finished slime left framebuffer residue");
}

void suitLayers()
{
    auto resources = fixture();
    resources.casque[25].indices[0] = 0;
    const hud::Renderer renderer(std::move(resources));
    hud::State state;
    state.health = 850;
    std::vector<std::uint32_t> base(64000, 0);
    check(renderer.draw(base, state), "Clean visor failed");
    constexpr int layers[][3] = {{129,175,23}, {141,175,24}, {125,161,21},
                                  {147,161,22}, {135,164,25}, {134,155,26}};
    auto pixels = base;
    for (unsigned i = 0; i < 6; ++i) {
        state.suitFlashes = 1u << i;
        const auto [x,y,index] = layers[i];
        check(renderer.draw(pixels, state) && pixels[y * 320 + x + 1] == color(index),
              "CASQUE marker used the wrong position or palette");
        check(pixels[155 * 320 + 134] == color(20), "Transparent helmet pixel overwrote the suit");
    }
    state.suitFlashes = 0;
    check(renderer.draw(pixels, state) && pixels == base, "Previous suit layer was not erased");
}

void weaponViews()
{
    auto r=fixture();
    r.weaponViews[0].indices[0]=0;
    const hud::Renderer renderer(r);
    constexpr int pos[6][2]{{148,122},{144,113},{147,116},{147,100},{137,117},{148,103}};
    for(unsigned id=0;id<6;++id) {
        hud::State state; state.weapon=id;
        std::vector<std::uint32_t> pixels(320*200,0xabcdef12);
        check(renderer.draw(pixels,state),"Idle weapon composition failed");
        const int x=pos[id][0], y=pos[id][1];
        check(pixels[y*320+x+1]==color(110+id),"Idle weapon uses wrong frame/position/palette");
        check(pixels[(y-1)*320+x]==0xabcdef12,"Idle weapon moved above original rectangle");
        if(id==0) check(pixels[y*320+x]==0xabcdef12,"Transparent weapon pixel destroyed scene");
        check(pixels[75*320+160]==color(121+id*2),"Idle reticle missing");
        state.health=0; pixels.assign(320*200,0xabcdef12); renderer.draw(pixels,state);
        check(pixels[y*320+x+1]==0xabcdef12,"Dead player retained first-person weapon");
    }
}
void firingComposition()
{
    const hud::Renderer renderer(fixture());
    for(unsigned id=0;id<6;++id) for(unsigned phase=0;phase<4;++phase) {
        const auto& d=player::weaponDefinitions[id];
        hud::State state;state.weapon=id;state.firing=true;state.barrelPhase=phase;
        std::vector<std::uint32_t> pixels(320*200,0xabcdef12);
        check(renderer.draw(pixels,state),"Weapon fire composition failed");
        const auto offset=d.muzzle[d.alternating?(phase==3?1:phase):0];
        check(pixels[75*320+160]==color(121+id*2),"Optical-axis reticle missing during firing");
        check(pixels[(d.gunY+5)*320+d.gunX+offset[0]]==color(d.alternating?110+id:120+id*2),
              "Muzzle/gun overlap order differs from original alternating flag");
        check(pixels[150*320+160]==color(2),"Firing animation overwrote HUD panel");
    }
}
void composition()
{
    check(extremis::helmetMargin(INT_MIN) == 0 && extremis::helmetMargin(INT_MAX) == 0 &&
          extremis::helmetMargin(-1) == 0 && extremis::helmetMargin(150) == 0,
          "Rows outside the helmet must have no margin");
    constexpr int expected[] = {60, 48, 40, 32, 24, 20, 16, 12, 8, 4};
    for (int y = 0; y < 150; ++y) {
        const int row = std::min(y, 149 - y);
        check(extremis::helmetMargin(y) == (row < 10 ? expected[row] : 0),
              "Wide border and native corner rows disagree");
    }
    auto resources = fixture();
    resources.casque[42].indices[1] = 0; // Transparent A pixel must preserve the scene.
    const hud::Renderer renderer(resources);
    hud::State state;
    std::vector<std::uint32_t> pixels(320*200,0xabcdef12);
    check(renderer.draw(pixels,state), "HUD rejected complete framebuffer");
    check(pixels[150*320+160] == color(2) && pixels[149*320+160] == 0xabcdef12,
          "Panel escaped reserved rows or scene was cleared");
    check(pixels[162*320+68] == color(18) && pixels[178*320+68] == color(17),
          "Oxygen/health position or graphic swapped");
    check(pixels[155*320+125] == color(20) && pixels[171*320] == color(5) &&
          pixels[155*320+183] == color(0), "Body, radar or inventory rectangle shifted");
    check(pixels[0] == color(3) && pixels[319] == color(3) &&
          pixels[9*320+3] == color(3) && pixels[9*320+4] == 0xabcdef12 &&
          pixels[140*320+3] == color(4) && pixels[140*320+4] == 0xabcdef12 &&
          pixels[149*320+59] == color(4) && pixels[149*320+60] == 0xabcdef12,
          "Mirrored helmet corners or row-prefix limits differ");
    state.oxygen = 144000; state.health = 500;
    renderer.draw(pixels,state);
    for (int x = 0; x < 43; ++x) {
        check(pixels[162*320+68+x] == color(x < 21 ? 19 : 18) &&
              pixels[178*320+68+x] == color(x < 21 ? 19 : 17),
              "Original empty-left indicator direction/rounding changed");
    }
    state.health = INT_MIN; state.oxygen = INT_MAX;
    renderer.draw(pixels,state);
    check(pixels[178*320+110] == color(19) && pixels[162*320+68] == color(18),
          "Indicator bounds overflowed or did not clamp");
    state.weapon = 0; state.ammunition = 123;
    renderer.draw(pixels,state);
    check(pixels[170*320+263] == color(100) && pixels[188*320+265] == color(28) &&
          pixels[188*320+269] == color(29) && pixels[188*320+273] == color(30),
          "Weapon icon, decimal glyphs or original number coordinates differ");
    state.weapon = UINT_MAX; state.detector.phase = UINT_MAX;
    state.message = "A\r\nB";
    renderer.draw(pixels,state);
    check(pixels[170*320+263] == color(0) && pixels[171*320] == color(13),
          "Invalid visual selection read outside assets");
    check(pixels[16*320+8] == color(43) && pixels[16*320+9] == 0xabcdef12 &&
          pixels[27*320+8] == color(44), "Font mapping, transparency or CR/LF differs");
    std::string longText(100000,'A');
    state.message = longText;
    renderer.draw(pixels,state);
    check(pixels[150*320+160] == color(2), "Message overwrote the panel");
    std::vector<std::uint32_t> wrong(320*200+1,123);
    check(!renderer.draw(wrong,state) && std::all_of(wrong.begin(),wrong.end(),[](auto p){return p==123;}),
          "Invalid framebuffer was written");
    state = {};
    renderer.draw(pixels,state);
    check(pixels[178*320+68] == color(17), "Indicator did not recover on next composition");
    state.oxygenBottle = true; state.cards = 1; state.injectors = 1;
    renderer.draw(pixels,state);
    check(pixels[157*320+184] == color(37) && pixels[171*320+205] == color(38) &&
          pixels[168*320+215] == color(39),"Single equipment coordinates differ from EXE");
    state.cards = 2; state.injectors = 2;
    renderer.draw(pixels,state);
    check(pixels[161*320+205] == color(38) && pixels[181*320+205] == color(38) &&
          pixels[157*320+215] == color(39) && pixels[178*320+215] == color(39),
          "Multiple equipment coordinates differ from EXE tables");
    state.cards = UINT_MAX; state.injectors = UINT_MAX;
    renderer.draw(pixels,state);
    check(pixels[157*320+205] == color(38) && pixels[171*320+205] == color(38) &&
          pixels[185*320+205] == color(38),"Card count did not clamp to original three slots");
    state = {};
    renderer.draw(pixels,state);
    check(pixels[157*320+184] == color(0) && pixels[171*320+205] == color(0) &&
          pixels[178*320+215] == color(0),"Removed inventory left stale HUD icons");
    state.messages[0] = "A\r\nB"; state.messages[1] = "C";
    renderer.draw(pixels,state);
    check(pixels[16*320+8] == color(43) && pixels[27*320+8] == color(44) &&
          pixels[41*320+8] == color(45),"Queued messages lost original CR and 14-row separation");
}

void validation()
{
    for (int kind = 0; kind < 6; ++kind) {
        auto r = fixture();
        if (kind == 0) r.casque.pop_back();
        if (kind == 1) r.casque[1].width = 319;
        if (kind == 2) r.casque[42].indices.pop_back();
        if (kind == 3) r.weaponIcons[0].height = 31;
        if (kind == 4) r.casque[36].height = 37;
        if (kind == 5) std::swap(r.casque[39].width, r.casque[39].height);
        extremis_test::expectRejection([&] { hud::Renderer invalid(std::move(r)); },
                                       "Malformed HUD assets accepted");
    }
    extremis_test::expectRejection([&] { hud::load("/nonexistent-inextremis-hud-data"); },
                                   "Missing HUD assets accepted");
}

void realVitalsBars()
{
    player::Vitals vitals;
    vitals.update(60,true);
    vitals.applyDamage(500);
    hud::State state;
    state.health = vitals.health();
    state.oxygen = vitals.oxygen();
    const hud::Renderer renderer(fixture());
    std::vector<std::uint32_t> pixels(320*200,0);
    check(renderer.draw(pixels,state),"Real vitals HUD composition failed");
    check(pixels[162*320+68] == color(19) && pixels[162*320+69] == color(18) &&
          pixels[178*320+88] == color(19) && pixels[178*320+89] == color(17),
          "Live internal units do not match original bar quantization");
    vitals.update(1800,true);
    state.oxygen = vitals.oxygen();
    renderer.draw(pixels,state);
    check(pixels[162*320+110] == color(19),"Oxygen death did not empty entire HUD bar");
}

void presentation()
{
    for (const auto size : {SDL_Point{320,200},{960,600},{1920,1080},{600,960},{1,1}}) {
        const auto p = hud::presentation(size.x,size.y);
        check(p.x >= 0 && p.y >= 0 && p.x+p.width <= size.x+0.001 &&
              p.y+p.height <= size.y+0.001 && std::abs(p.width/p.height-4.0f/3) < 1e-5,
              "HUD presentation stretches aspect or exceeds output");
    }
    check(hud::presentation(0,600).width == 0,"Zero-size output not handled");
}

void integration()
{
    const hud::Renderer hudRenderer(fixture());
    for (const auto size : {SDL_Point{320,240},SDL_Point{960,600},SDL_Point{300,500}}) {
        vortex::presentation::Display display;
        check(display.openSurface(size.x, size.y, SDL_PIXELFORMAT_RGBA32), "Cannot create software HUD test target");
        FirstPersonRenderer view(display.renderer());
        game_lab::Level level{};
        const wall_textures::PlaneBank planes{{1,1,{{10,20,30}}},{1,1,{{40,50,60}}}};
        const sprites::Scene scene{};
        SDL_SetRenderDrawColor(display.renderer(),0,0,0,255);
        SDL_RenderClear(display.renderer());
        check(view.draw(level,{},nullptr,nullptr,nullptr,&planes,&scene,&hudRenderer) &&
              SDL_RenderPresent(display.renderer()),"3D/HUD composition failed");
        Uint8 r,g,b,a;
        const auto fit = hud::presentation(size.x,size.y);
        const int x = int(fit.x+fit.width*160/320), y = int(fit.y+fit.height*150.5/200);
        check(SDL_ReadSurfacePixel(display.surface(),x,y,&r,&g,&b,&a) && r == 2 && g == 0,
              "HUD panel moved during SDL scaling");
        // Exercise texture and framebuffer replacement in both directions.
        check(view.draw(level,{},nullptr,nullptr,nullptr,&planes) &&
              view.draw(level,{},nullptr,nullptr,nullptr,&planes,&scene,&hudRenderer),
              "Switching full-window/helmet framebuffers failed");
    }
}

std::vector<std::uint8_t> bytes(const std::filesystem::path& path)
{
    std::ifstream file(path,std::ios::binary);
    check(bool(file), "Cannot read original HUD resource");
    return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}

void pickupPresentation(const std::filesystem::path& directory)
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    const extremis_test::SdlSubsystem videoSession(SDL_INIT_VIDEO, "Pickup video initialization failed");
    vortex::presentation::Display display;
    check(display.open({"Pickup presentation", 640, 480, SDL_WINDOW_HIDDEN}, extremis_test::softwareRenderer),
          "Cannot create pickup presentation target");
    const hud::Renderer visor(hud::load(directory));
    const auto resources=interaction::load(directory);
    const interaction::Renderer interfaces(resources);
    for (auto item : {interaction::Consumable::Injector, interaction::Consumable::Oxygen}) {
        const auto& film = resources.movie(item);
        const auto count = item == interaction::Consumable::Injector ? 10u : 8u;
        check(interfaces.hasMovie(item) && film.frames.size() == count && film.hasCompleteFrames(),
              "Missing original consumable frames");
        interaction::State movie;
        movie.phase = interaction::Phase::Movie;
        movie.consumable = item;
        std::vector<std::uint32_t> pixels(64000, 0x123456ff);
        for (movie.frame = 0; movie.frame < count; ++movie.frame) {
            check(interfaces.draw(pixels, movie), "Invalid movie page");
            const auto& page = film.frames[movie.frame];
            for (std::size_t p = 0; p < pixels.size(); ++p)
                check(pixels[p] == film.palette[page[p]], "Movie was cropped, tinted or overlaid");
        }
        check(!interfaces.draw(pixels, movie), "Out-of-range movie page accepted");
    }
    const auto keypadInk=resources.palette[102];
    VideoRenderSettings video;
    video.preferences.fisheyeEnabled=true;
    FirstPersonRenderer view(display.renderer(),&video), reference(display.renderer());
    view.enableRenderWorkers();
    const game_lab::Level level{};
    const auto clear=[&] {
        check(SDL_SetRenderDrawColor(display.renderer(),0,0,0,255) &&
              SDL_RenderClear(display.renderer()),"Pickup clear failed");
    };
    const auto capture=[&] {
        auto* image=SDL_RenderReadPixels(display.renderer(),nullptr);
        check(image!=nullptr,"Pickup capture failed");
        return vortex::presentation::FrameSurface(image);
    };
    const auto equal=[](const SDL_Surface& a,const SDL_Surface& b) {
        if(a.w!=b.w || a.h!=b.h || a.format!=b.format) return false;
        const int bytes=a.w*SDL_BYTESPERPIXEL(a.format);
        for(int y=0;y<a.h;++y) {
            const auto* row=static_cast<const unsigned char*>(a.pixels)+y*a.pitch;
            const auto* other=static_cast<const unsigned char*>(b.pixels)+y*b.pitch;
            if(!std::equal(row,row+bytes,other)) return false;
        }
        return true;
    };
    const auto draw=[&](const interaction::State* state,extremis::PaletteTint tint={}) {
        clear();
        check(view.draw(level,{},nullptr,nullptr,nullptr,nullptr,nullptr,&visor,{},&interfaces,state,
                        nullptr,nullptr,nullptr,nullptr,nullptr,tint),
              "Pickup view draw failed");
        return capture();
    };
    const auto referenceFrame=[&](const interaction::State& state) {
        std::vector<std::uint32_t> logical(64000,0x123456ff);
        check(interfaces.draw(logical,state),"Pickup logical frame draw failed");
        clear();
        check(reference.drawFrame(logical),"Pickup reference draw failed");
        return capture();
    };
    const std::filesystem::path captures="build/pickup-captures";
    std::filesystem::create_directories(captures);
    unsigned mismatches=0;
    for(const auto size:{SDL_Point{640,480},SDL_Point{960,540},SDL_Point{1260,540}}) {
        check(SDL_SetWindowSize(display.window(),size.x,size.y),"Pickup window resize failed");
        SDL_PumpEvents();
        for(unsigned aspect=0;aspect<4;++aspect) for(int scale:{1,2,3,4,5,6,0}) {
            video.preferences.aspectChoice=aspect;
            video.mode={std::max(1,scale),scale==0,size.x,size.y,{}};
            auto normal=draw(nullptr);
            check(normal->w==size.x && normal->h==size.y,"Pickup drawable size did not change");
            // The keypad is centered in the original DOS canvas inside each world view.
            const auto panel = [&] {
                const auto language = localization::Language::Spanish;
                const localization::ScopedLanguage languageScope(language);
                interaction::State keypad;
                keypad.selection = interaction::keypadExit;
                return draw(&keypad);
            }();
            const auto baseWidth=extremis::dosViewWidth(extremis::selectedAspect(aspect,size.x,size.y));
            const double displayHeight=std::min(double(size.y),size.x*240./baseWidth);
            for (int glyph=0;glyph<5;++glyph) {
                bool visible=false;
                const double left=size.x*.5+(91+4*glyph-160)*displayHeight/240;
                const double top=size.y*.5+(94-100)*displayHeight/200;
                for (int y=int(std::ceil(top));y<top+8*displayHeight/200;++y)
                    for (int x=int(std::ceil(left));x<left+3*displayHeight/240;++x) {
                        Uint8 r,g,b,a;
                        check(SDL_ReadSurfacePixel(panel.get(),x,y,&r,&g,&b,&a),"Keypad capture failed");
                        visible |= r==keypadInk.r && g==keypadInk.g && b==keypadInk.b;
                    }
                check(visible,"SALIR lost a glyph in the composed output");
            }
            auto optical=draw(nullptr,{0,{},true});
            bool hasGreen=false;
            for (int y=0;y<optical->h;y+=11) for (int x=0;x<optical->w;x+=11) {
                Uint8 r,g,b,a;
                check(SDL_ReadSurfacePixel(optical.get(),x,y,&r,&g,&b,&a) && r==0 && b==0,
                      "Optics did not cover the full scaled presentation");
                hasGreen |= g>0;
            }
            check(hasGreen && equal(*normal,*draw(nullptr)),"Optics output or color restoration failed");
            for(auto phase:{interaction::Phase::MovieIn,interaction::Phase::Movie,interaction::Phase::MovieOut}) {
                interaction::State state;
                state.phase=phase;
                state.frame=phase==interaction::Phase::MovieIn?0:11;
                state.movieSeconds=3*33.0/160;
                auto actual=draw(&state);
                auto expected=referenceFrame(state);
                if(!equal(*actual,*expected)) ++mismatches;
                if(aspect==3 && (scale==1 || scale==0) && phase==interaction::Phase::Movie) {
                    const auto name=std::to_string(size.x)+"x"+std::to_string(size.y)+"-"+std::to_string(scale);
                    check(SDL_SaveBMP(actual.get(),(captures/(name+".bmp")).string().c_str()) &&
                          SDL_SaveBMP(expected.get(),(captures/(name+"-reference.bmp")).string().c_str()) &&
                          SDL_SaveBMP(normal.get(),(captures/(name+"-hud.bmp")).string().c_str()),
                          "Pickup capture save failed");
                }
            }
            for (auto item : {interaction::Consumable::Injector, interaction::Consumable::Oxygen}) {
                interaction::State movie;
                movie.phase = interaction::Phase::Movie;
                movie.consumable = item;
                movie.frame = 4;
                const auto actual = draw(&movie, {0,{},true});
                check(equal(*actual, *referenceFrame(movie)), "Consumable escaped the full-screen movie path");
            }
            check(equal(*normal,*draw(nullptr)),"Returning from a movie altered gameplay presentation");
        }
    }
    interaction::State playing;
    playing.phase=interaction::Phase::Movie;
    for(const auto size:{SDL_Point{960,540},SDL_Point{640,480},SDL_Point{1260,540}}) {
        check(SDL_SetWindowSize(display.window(),size.x,size.y),"Resize during pickup failed");
        SDL_PumpEvents();
        video.mode={2,size.x==1260,size.x,size.y,{}};
        auto actual=draw(&playing);
        check(actual->w==size.x && actual->h==size.y,"Pickup retained the old drawable size");
        if(!equal(*actual,*referenceFrame(playing))) ++mismatches;
        playing.movieSeconds+=33.0/160;
    }
    if(mismatches) std::cerr<<mismatches<<" pickup frames differ from the opaque 4:3 reference\n";
    check(mismatches==0,"Pickup presentation differs from the opaque 4:3 reference");
}

void localizedHud(const hud::Renderer& hudRenderer)
{
    auto language = localization::Language::English;
    const localization::ScopedLanguage languageScope(language);
    hud::State state;
    state.message = "ATTENTION: AN ALIEN IS NEAR!!";
    extremis_test::drawTranslations(hudRenderer, state, language, "HUD rendering failed",
                                    "Localized HUD did not change pixels");
}

void originals(const std::filesystem::path& directory)
{
    const auto resources = hud::load(directory);
    bombComposition(resources);
    const auto raw = bytes(directory/"CASQUE.SPR");
    check(raw.size() >= 4 && resources.casque.size() <= (raw.size() - 4) / 4,
          "Incomplete original HUD directory");
    for (std::size_t i = 0; i < resources.casque.size(); ++i) {
        const auto p = 4+4*i;
        const std::size_t offset = unsigned(raw[p]) | (unsigned(raw[p + 1]) << 8) |
                                   (unsigned(raw[p + 2]) << 16) | (unsigned(raw[p + 3]) << 24);
        const auto& pixels = resources.casque[i].indices;
        // SPR offsets are relative to byte four and precede an eight-byte header.
        check(raw.size() >= 12 && offset <= raw.size() - 12 && pixels.size() <= raw.size() - 12 - offset,
              "Incomplete original HUD image");
        check(std::equal(pixels.begin(), pixels.end(), raw.data() + 12 + offset),
              "Original HUD decoded pixels changed");
    }
    const auto palette = bytes(directory/"PAL1.PAL");
    check(palette.size() >= 3 * 256, "Incomplete original HUD palette");
    for (std::size_t i = 0; i < 256; ++i)
        check(resources.palette[i].r == (palette[3*i]*255+31)/63 &&
              resources.palette[i].g == (palette[3*i+1]*255+31)/63 &&
              resources.palette[i].b == (palette[3*i+2]*255+31)/63,"HUD palette differs from PAL1");
    const hud::Renderer hudRenderer(resources);
    localizedHud(hudRenderer);
    const auto level = game_lab::loadLevel1(directory.parent_path()/"GAME.LAB").level;
    const auto materials = wall_textures::load(directory,1,1);
    const auto planes = wall_textures::loadPlanes(directory,1,1);
    const auto scene = sprites::loadScene(level,directory);
    const auto doors = doors::closedDoors(level);
    const auto startCamera = initialCamera(level);
    vortex::presentation::Display display;
    check(display.openSurface(960, 720, SDL_PIXELFORMAT_RGBA32), "Cannot create original HUD test target");
    FirstPersonRenderer view(display.renderer());
    hud::State preview; preview.weapon = 0;
    check(view.draw(level,startCamera,nullptr,&materials,&doors,&planes,&scene,&hudRenderer,preview)
          && SDL_RenderPresent(display.renderer()),"Original level/HUD integration failed");
    std::filesystem::create_directories("build/hud-debug");
    check(SDL_SaveBMP(display.surface(),"build/hud-debug/level1-hud.bmp"),"Cannot save diagnostic HUD frame");
    auto hurt = preview;
    hurt.health = 750;
    hurt.suitFlashes = 63;
    check(view.draw(level,startCamera,nullptr,&materials,&doors,&planes,&scene,&hudRenderer,hurt) &&
          SDL_RenderPresent(display.renderer()), "Native damage presentation failed");
    check(SDL_SaveBMP(display.surface(),"build/hud-debug/suit-damage.bmp"), "Cannot save damaged suit");
    for(unsigned id=0;id<6;++id) {
        preview.weapon=id;
        check(view.draw(level,startCamera,nullptr,&materials,&doors,&planes,&scene,&hudRenderer,preview)
              && SDL_RenderPresent(display.renderer()),"Original idle weapon/3D composition failed");
        check(SDL_SaveBMP(display.surface(),("build/hud-debug/step201-weapon-"+std::to_string(id)+".bmp").c_str()),
              "Cannot save original idle weapon composition");
    }
    for(unsigned id=0;id<6;++id) for(unsigned phase=0;phase<(id==2?4u:1u);++phase) {
        preview.weapon=id; preview.firing=true; preview.barrelPhase=phase;
        check(view.draw(level,startCamera,nullptr,&materials,&doors,&planes,&scene,&hudRenderer,preview)
              && SDL_RenderPresent(display.renderer()),"Original firing layers/scene/HUD composition failed");
        check(SDL_SaveBMP(display.surface(),("build/hud-debug/fire-"+std::to_string(id)+"-"+std::to_string(phase)+".bmp").c_str()),
              "Cannot save original firing composition");
    }
    // Exercise the new projectile Scene through the existing depth/sprite renderer.
    player::WeaponFire fire; fire.loadGraphics(directory,1);
    player::Inventory ammo; auto contents=std::uint16_t(0x400a); ammo.exchangeWeapon(contents);
    fire.update({}, {},ammo,{true,true},true,0); fire.update({}, {},ammo,{},true,1./60);
    preview.weapon=4; preview.firing=false;
    const game_lab::Level empty{};
    const Camera lookingAside{0,0,0.25};
    check(view.draw(empty,lookingAside,nullptr,nullptr,nullptr,&planes,nullptr,&hudRenderer,preview)
          && SDL_RenderPresent(display.renderer()),"Projectile reference render failed");
    const auto* before=static_cast<const std::uint8_t*>(display.surface()->pixels);
    const std::vector<std::uint8_t> without(before,before+display.surface()->pitch*display.surface()->h);
    check(view.draw(empty,lookingAside,nullptr,nullptr,nullptr,&planes,nullptr,&hudRenderer,preview,
                    nullptr,nullptr,&fire.scene()) && SDL_RenderPresent(display.renderer()),"Projectile Scene render failed");
    const auto* after=static_cast<const std::uint8_t*>(display.surface()->pixels);
    check(!std::equal(without.begin(),without.end(),after),"Original projectile pixels were not composed");
    check(SDL_SaveBMP(display.surface(),"build/hud-debug/fire-projectile.bmp"),"Cannot save projectile composition");
    // Native MONS1 scenes pass through the same production compositor/depth buffer.
    enemies::System enemies; enemies.load(level,directory);
    player::Vitals vitals;
    const Camera combatView{4100,2530,-1.5707963267948966};
    const auto world=collision::staticWorld(level);
    preview.weapon=0; preview.firing=false;
    enemies.update(level,combatView,world,vitals,0,true);
    for(unsigned stage=0;stage<5;++stage) {
        if(stage==1) for(unsigned tick=0;tick<4;++tick) enemies.update(level,combatView,world,vitals,1./18,true);
        if(stage==2) { enemies.hit(0,0,0); enemies.update(level,combatView,world,vitals,1./18,true); }
        if(stage==3) { enemies.hit(0,4,0); enemies.update(level,combatView,world,vitals,1./18,true); }
        if(stage==4) for(unsigned tick=0;tick<8;++tick) enemies.update(level,combatView,world,vitals,1./18,true);
        check(view.draw(level,combatView,nullptr,&materials,&doors,&planes,&scene,&hudRenderer,preview,
                        nullptr,nullptr,nullptr,&enemies.scene()) && SDL_RenderPresent(display.renderer()),
              "Native enemy state composition failed");
        check(SDL_SaveBMP(display.surface(),("build/hud-debug/step203-enemy-"+std::to_string(stage)+".bmp").c_str()),
              "Cannot save native enemy state composition");
    }
    // Paso204: full original death/GOUTTE composition and detector through walls.
    enemies.load(level,directory); vitals.reset();
    const Camera deathView{4100,2400,-1.5707963267948966};
    enemies.hit(0,4,0); enemies.update(level,deathView,world,vitals,0,true);
    for(unsigned tick=0;tick<8;++tick) enemies.update(level,deathView,world,vitals,1./18,true);
    preview.batteryCharge=144000; preview.batteryInUse=true;
    for(unsigned stage=0;stage<=42;++stage) {
        if(stage) enemies.update(level,deathView,world,vitals,1./18,true);
        preview.slimePhase=enemies.effects().slimePhase();
        preview.detector=detector::scan(level,enemies.records(),deathView,enemies.simulationTicks(),true);
        if(stage==0 || stage==1 || stage==2 || stage==9 || stage==10 || stage==14 || stage==25 || stage==42) {
            check(view.draw(level,deathView,nullptr,&materials,&doors,&planes,&scene,&hudRenderer,preview,
                            nullptr,nullptr,nullptr,&enemies.scene(),&enemies.effects().objects()) && SDL_RenderPresent(display.renderer()),
                  "Original explosion/slime/radar composition failed");
            check(SDL_SaveBMP(display.surface(),("build/hud-debug/step204-death-"+std::to_string(stage)+".bmp").c_str()),
                  "Cannot save original204 effects");
        }
    }
    enemies.load(level,directory);
    preview.slimePhase.reset(); preview.detector=detector::scan(level,enemies.records(),startCamera,3,true);
    check(view.draw(level,startCamera,nullptr,&materials,&doors,&planes,&scene,&hudRenderer,preview,
                    nullptr,nullptr,nullptr,&enemies.scene()) && SDL_RenderPresent(display.renderer()),"Native detector level view failed");
    check(SDL_SaveBMP(display.surface(),"build/hud-debug/step204-radar.bmp"),"Cannot save native radar");
    preview.detector={}; preview.batteryCharge=-1; preview.batteryInUse=false;
    player::WeaponFire muzzle; muzzle.loadGraphics(directory,1); player::Inventory muzzleAmmo;
    const collision::World target{{{800,-1000},{800,1000}}};
    for(unsigned stage=0;stage<6;++stage) {
        muzzle.update({},target,muzzleAmmo,stage==0?player::FireTrigger{true,true}:player::FireTrigger{},true,stage==0?0:1./60);
        preview.firing=muzzle.firing(); preview.barrelPhase=muzzle.barrelPhase();
        preview.ammunition=muzzleAmmo.ammunition();
        check(view.draw(empty,{},nullptr,nullptr,nullptr,&planes,nullptr,&hudRenderer,preview,
                        nullptr,nullptr,&muzzle.scene()) && SDL_RenderPresent(display.renderer()),
              "Native muzzle flight composition failed");
        check(SDL_SaveBMP(display.surface(),("build/hud-debug/step203-flight-"+std::to_string(stage)+".bmp").c_str()),
              "Cannot save native muzzle flight composition");
    }
    preview.weapon=0; preview.firing=false;
    const interaction::Renderer interfaces(interaction::load(directory));
    interaction::State modal;
    check(view.draw(level,startCamera,nullptr,&materials,&doors,&planes,&scene,&hudRenderer,
                    preview,&interfaces,&modal) && SDL_RenderPresent(display.renderer()),
          "Original modal/3D/HUD integration failed");
    std::filesystem::create_directories("build/panel-debug");
    check(SDL_SaveBMP(display.surface(),"build/panel-debug/level1-code-interface.bmp"),
          "Cannot save original interaction integrated frame");
    std::cout << "Original CASQUE pixels/PAL1 and level 1 integration verified.\n";
}
} // namespace

int main(int argc, char* argv[])
{
    try {
        validation();
        composition();
        radarComposition();
        bombComposition(fixture());
        slimeComposition();
        suitLayers();
        weaponViews();
        firingComposition();
        realVitalsBars();
        presentation();
        integration();
        if (argc == 2) {
            const auto before = SDL_WasInit(SDL_INIT_VIDEO);
            pickupPresentation(argv[1]);
            check(SDL_WasInit(SDL_INIT_VIDEO) == before, "Pickup test leaked the SDL video subsystem");
            originals(argv[1]);
        }
        std::cout << "Original HUD layout, limits, glyphs and software presentation passed.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
