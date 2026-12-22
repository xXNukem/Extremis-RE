#include "language_fixture.h"
#include "panel_fixture.h"
#include "keypad_fixture.h"
#include "test_check.h"
#include "test_sdl.h"
#include "extremis/ui/original_interactions.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/interface_font.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/world/original_travel.h"
#include "app/session/item_session.h"
#include "app/session/shuttle_session.h"
#include "extremis/cinematics/playback_result.h"
#include "app/startup/port_menu.h"
#include "extremis/gameplay/player/continuation.h"
#include "extremis/gameplay/player/survival_session.h"
#include "extremis/audio/game_audio.h"
#include "extremis/world/door_control.h"

#include <SDL3/SDL.h>
#include <vortex/core/graphics/indexed_palette.h>
#include <vortex/platform/sdl_presentation.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {
using extremis_test::check;

constexpr std::array allScreens{
    interaction::Screen::Code, interaction::Screen::Supply, interaction::Screen::Weapon,
    interaction::Screen::Cards, interaction::Screen::Reader, interaction::Screen::Plan,
    interaction::Screen::Codes, interaction::Screen::Inventory, interaction::Screen::Elevator
};

interaction::Resources fixture()
{
    interaction::Resources r;
    r.pickupMovie.frames.assign(5,std::vector<std::uint8_t>(64000));
    const auto fill=[](unsigned count) {
        std::vector<spr_format::Image> result;
        result.reserve(count);
        for(unsigned i=0;i<count;++i) result.push_back({1,1,0,0,{std::uint8_t(i+1)}});
        return result;
    };
    r.keyboard=fill(10); r.supplies=fill(31); r.weapons=fill(26); r.inventory=fill(27);
    r.letters=fill(76); r.reader=fill(5); r.plan=fill(5);
    r.supplyDoor=fill(1); r.weaponDoor=fill(1); r.planDoor=fill(1);
    r.supplyOpening=fill(12); r.weaponOpening=fill(11);
    r.codes=fill(10); r.elevator=fill(10);
    const auto resize=[](spr_format::Image& s,int w,int h,std::uint8_t color) {
        s={w,h,0,0,std::vector<std::uint8_t>(w*h,color)};
    };
    for(auto* bank:{&r.supplyDoor,&r.weaponDoor,&r.planDoor}) resize((*bank)[0],196,128,1);
    resize(r.supplyOpening[0],196,100,1); resize(r.weaponOpening[0],196,100,1);
    resize(r.keyboard[0],196,100,1); resize(r.supplies[12],196,100,13);
    resize(r.weapons[12],196,100,13); resize(r.inventory[0],184,180,1);
    resize(r.reader[0],196,100,1); resize(r.plan[0],196,100,1);
    resize(r.codes[0],196,100,1); resize(r.elevator[0],196,100,1);
    r.tinyFont.assign(278,0); r.tinyFont[0]=3; r.tinyFont[1]=5;
    std::fill(r.tinyFont.begin()+2,r.tinyFont.begin()+98,255);
    r.smallFont.assign(634,0); r.smallFont[0]=3; r.smallFont[1]=8;
    std::fill(r.smallFont.begin()+2,r.smallFont.begin()+98,255);
    for(unsigned i=0;i<256;++i) r.palette[i]={std::uint8_t(i),0,0};
    return r;
}
std::uint32_t color(unsigned i) {return (i<<24)|255;}
void graphics()
{
    interaction::State panel;
    panel.screen = interaction::Screen::Inventory;
    check(interaction::hitTest(panel, {151, 100}) == 3 && interaction::hitTest(panel, {151, 124}) == 4,
          "Second inventory label lines did not select cards or bomb");
    panel.screen = interaction::Screen::Supply;
    check(interaction::hitTest(panel, {92, 102}) == 0 && interaction::hitTest(panel, {122, 102}) == 1 &&
          !interaction::hitTest(panel, {107, 102}), "Locker choices have ambiguous click targets");
    panel.offers = {{0x2064, player::emptyPanel, 0, 0, 0, player::Transfer::Capacity}};
    check(interaction::hitTest(panel, {92, 102}) != 0, "Hidden Yes button accepted a click");
    const auto resources=fixture(); const interaction::Renderer renderer(resources);
    // A public state can outlive a transition. A fully clipped sprite must
    // stay offscreen when a stale frame would overflow a signed displacement.
    const auto clipped = [&](interaction::Screen screen, interaction::Phase phase) {
        interaction::State state;
        state.screen = screen;
        state.phase = phase;
        state.codeAccepted = true;
        const auto frame = [&](unsigned index) {
            std::vector<std::uint32_t> pixels(320 * 200, 0xabcdef12);
            state.frame = index;
            check(renderer.draw(pixels, state), "Clipped transition failed");
            return pixels;
        };
        // The three independent reader lights use the low six frame bits.
        // Match their phase while keeping the reference displacement in range.
        const auto outside = frame(1023);
        if (screen == interaction::Screen::Reader) {
            check(outside[58 * 320 + 164] == color(3) && outside[58 * 320 + 198] == color(4) &&
                  outside[74 * 320 + 198] == color(5), "Reader lights must keep their own animation");
        }
        check(frame(INT_MAX) == outside && frame(UINT_MAX) == outside,
              "Offscreen transition wrapped back into the panel");
    };
    clipped(interaction::Screen::Supply, interaction::Phase::PanelSlide);
    clipped(interaction::Screen::Code, interaction::Phase::HandIn);
    clipped(interaction::Screen::Code, interaction::Phase::HandOut);
    clipped(interaction::Screen::Elevator, interaction::Phase::HandIn);
    clipped(interaction::Screen::Reader, interaction::Phase::CardWithdraw);
    for (const auto screen : allScreens) {
        interaction::State s; s.screen=screen; s.contents=0x2064; s.cards={1,0x1001,-1};
        std::vector<std::uint32_t> pixels(320*200,0xabcdef12);
        check(renderer.draw(pixels,s),"Original modal draw failed");
        if(screen==interaction::Screen::Supply)
            check(pixels[32*320+75]==color(10),"Supply label confused one-based EXE sprite IDs with indices");
        if(screen!=interaction::Screen::Cards && screen!=interaction::Screen::Inventory) {
            check(pixels[25*320+62]==color(screen==interaction::Screen::Supply || screen==interaction::Screen::Weapon?13:1),
                  "Modal base not at recovered (62,25)");
            check(pixels[150*320+160]==0xabcdef12,"Viewport modal overwrote HUD");
        } else check(pixels[10*320+68]==color(1),"Inventory modal base not at (68,10)");
        check(pixels.front()==0xabcdef12 && pixels.back()==0xabcdef12,"Modal escaped framebuffer bounds");
        s.selection=~0u; s.contents=0xffff; s.entered=std::string(1000,'A');
        s.notice=std::string(10000,'A'); s.cards={0x7fff,0xffff,0x2001};
        check(renderer.draw(pixels,s),"Defensive malformed-state modal draw failed");
        for (int size:{0,319*200,320*200+1}) {
            std::vector<std::uint32_t> wrong(size,123);
            check(!renderer.draw(wrong,s) && std::all_of(wrong.begin(),wrong.end(),[](auto p){return p==123;}),
                  "Wrong framebuffer modified");
        }
    }
    auto bad = resources;
    bad.smallFont[2] = 254;
    extremis_test::expectRejection([&] { interaction::Renderer invalid(bad); },
                                   "Invalid font bitmap mapping accepted");
    bad = resources;
    bad.supplies[12].indices.pop_back();
    extremis_test::expectRejection([&] { interaction::Renderer invalid(bad); },
                                   "Truncated modal sprite accepted");
    extremis_test::expectRejection([&] { interaction::load("/missing-original-interface-assets"); },
                                   "Missing modal resources accepted");
}
void checksum()
{
    check(interaction::codeChecksum("ABABBC")==90,"EXE weighted byte checksum differs");
    check(interaction::codeChecksum("LLLLLL")==std::uint8_t(11*63),"Checksum did not wrap BL");
    check(!interaction::codeChecksum("ABC") && !interaction::codeChecksum("ABCDEM"),"Invalid code accepted");
    check(interaction::cardName(1)=="E001" && interaction::cardName(0x1001)=="C001",
          "Original card type/decimal encoding differs");
}
struct Session {
    GameAudio audio;
    SurvivalSession player;
    ItemSession items;
    UserSettings settings;
    Camera camera{50,100,0};
    collision::World obstacles;
    std::vector<doors::Door> doors{{7,{}}};
    game_lab::Level level;
    DoorControl control{obstacles,doors,level};
    Session(std::uint16_t type=0x3205,std::uint16_t contents=0x2064) {
        level.connectionStates.resize(8); level.connectionStates[7]=0x400;
        const auto sector = extremis_test::panelSector(type, contents);
        level.sectors.push_back(sector);
        if(type==0x3002 && contents<interaction::original::lifts.size()) {
            const auto& routes=interaction::original::lifts[contents].routes;
            const auto source=std::find_if(routes.begin(),routes.end(),[](const auto& r){return r.exists;});
            check(source != routes.end(), "Lift fixture has no source");
            level.zoneIndex=source->zone;level.sectors.clear();level.sectors.resize(source->sector+1);
            level.sectors[source->sector]=sector;camera.sector=source->sector;
        }
        level.accessCode=90; level.codeTargets={0,1}; items.load(level);
    }
    auto carried() const
    {
        const auto& i = player.inventory();
        std::array<int, 6> ammo{};
        for (unsigned slot = 0; slot < ammo.size(); ++slot) ammo[slot] = i.weaponSlotAmmunition(slot);
        return std::make_tuple(player.vitals().health(), player.vitals().oxygen(), i.cards(), i.injectors(),
                               i.oxygenReserve(), i.weapon(), i.ammunition(), ammo, i.batteryCharge(),
                               i.batteryMode(), i.mine());
    }
    void tick(bool active=true) {
        items.update(&camera,active,obstacles,player,audio,&control,1.0/70.0,false,settings.ignoreLockerCodes);
    }
    void settle() {
        for(unsigned i=0;i<600 && items.modal() &&
            items.interfaceState()->phase!=interaction::Phase::Ready &&
            (items.interfaceState()->phase!=interaction::Phase::CardResult || items.interfaceState()->cardAccepted);++i) tick();
    }
    void tap(SDL_Scancode code) {
        SDL_Event e{}; e.type=SDL_EVENT_KEY_DOWN; e.key.windowID=17; e.key.scancode=code;
        items.handleEvent(e,17); tick();
        e.type=SDL_EVENT_KEY_UP; items.handleEvent(e,17);
    }
    void press(SDL_Scancode code) {
        tap(code);
        settle();
    }
    void enterLetters(std::string_view value, SDL_Scancode confirm)
    {
        check(items.modal() && items.interfaceState()->screen == interaction::Screen::Code,
              "Expected the zone keypad before entering a code");
        extremis_test::enterLetters(items, value, confirm, [this](SDL_Scancode key) { press(key); });
    }

    void code(std::string_view value = "IJEKAH")
    {
        enterLetters(value, SDL_SCANCODE_SPACE);
        press(SDL_SCANCODE_SPACE);
    }
};
void zoneAuthorizations()
{
    using interaction::Screen;
    const auto* checkpoint = continuation::find("ATILAHUN");
    check(checkpoint && checkpoint->zone != 0, "Missing continuation in another zone");
    Session s;
    const auto openZone = [&](unsigned zone, Screen expected, const char* message) {
        if (s.items.modal()) s.press(SDL_SCANCODE_BACKSPACE);
        s.level.zoneIndex = zone;
        s.level.accessCode = interaction::codeChecksum(interaction::original::codes[zone].letters);
        s.items.load(s.level);
        s.press(SDL_SCANCODE_E);
        check(s.items.modal() && s.items.interfaceState()->screen == expected, message);
    };
    const auto other = checkpoint->zone;
    openZone(0, Screen::Code, "New game started with its zone authorized");
    s.code();
    openZone(other, Screen::Code, "Authorization leaked to another zone");
    s.code("AAAAAA");
    openZone(0, Screen::Supply, "Returning to an authorized zone required its code again");
    openZone(other, Screen::Code, "An incorrect code authorized the zone on return");
    s.code(interaction::original::codes[other].letters);
    openZone(0, Screen::Supply, "Authorizing a second zone revoked the first");
    openZone(other, Screen::Supply, "Second zone lost its own authorization");

    s.items.resetPlans();
    openZone(0, Screen::Code, "Party reset retained the initial authorization");
    s.code();
    openZone(other, Screen::Code, "Party reset retained the second authorization");
    s.code(interaction::original::codes[other].letters);

    // A committed password start creates a fresh ItemSession and loads the checkpoint zone.
    s.items = ItemSession{};
    openZone(checkpoint->zone, Screen::Code, "Continuation inherited its starting zone's authorization");
    openZone(0, Screen::Code, "Continuation inherited another zone's authorization");
}
void keypadExit()
{
    Session s;
    for (const auto cancel : {SDL_SCANCODE_E,SDL_SCANCODE_ESCAPE,SDL_SCANCODE_BACKSPACE}) {
        s.press(SDL_SCANCODE_E);
        check(s.items.interfaceState()->entered.empty() && !s.items.interfaceState()->codeAccepted,
              "Cancelled keypad retained input or authorization");
        if (cancel!=SDL_SCANCODE_E) s.press(SDL_SCANCODE_E); // Partial code.
        s.press(SDL_SCANCODE_S); s.press(SDL_SCANCODE_DOWN);
        s.press(SDL_SCANCODE_RIGHT);
        check(s.items.interfaceState()->selection==interaction::keypadExit,"Exit unreachable");
        s.press(SDL_SCANCODE_W);
        check(s.items.interfaceState()->selection==7,"Cannot return from Exit to second key row");
        s.press(SDL_SCANCODE_DOWN); s.press(cancel);
        check(!s.items.modal() && !s.items.planTransferred(),"Keypad cancellation failed");
    }
    // Even a complete valid entry must be discarded when the selected button is Exit.
    s.press(SDL_SCANCODE_E);
    s.enterLetters("IJEKAH", SDL_SCANCODE_E);
    s.press(SDL_SCANCODE_DOWN);
    SDL_Event confirm{};
    confirm.type=SDL_EVENT_KEY_DOWN; confirm.key.windowID=17; confirm.key.scancode=SDL_SCANCODE_E;
    s.items.handleEvent(confirm,17); s.tick();
    check(s.items.modal() && s.items.interfaceState()->phase==interaction::Phase::Closing &&
          !s.items.interfaceState()->codeAccepted,"Exit submitted the code or skipped closing animation");
    confirm.type=SDL_EVENT_KEY_UP; s.items.handleEvent(confirm,17); s.settle();
    s.press(SDL_SCANCODE_E);
    check(s.items.modal() && s.items.interfaceState()->screen==interaction::Screen::Code &&
          s.items.interfaceState()->entered.empty(),"Exit authorized the next visit");
    auto r=fixture();
    for (char c : std::string("SALIR")) r.smallFont[2+c-32]=0;
    r.smallFont[98]=128;
    const interaction::Renderer renderer(r);
    auto language=localization::Language::Spanish;
    const localization::ScopedLanguage languageScope(language);
    interaction::State state;
    std::vector<std::uint32_t> pixels(320*200);
    for (auto key : {0u,interaction::keypadExit}) {
        state.selection=key;
        renderer.draw(pixels,state);
        check(pixels[92*320+88]==color(key ? 102 : 220),"Exit focus border missing");
        for (int i=0;i<5;++i) check(pixels[94*320+91+4*i]==color(102),"SALIR glyph missing");
    }
}
void lockerCodePreference()
{
    using interaction::Screen;
    for (const auto& [type,screen] : {std::pair{0x3205,Screen::Supply},std::pair{0x3104,Screen::Weapon}}) {
        Session s(type,type==0x3104?0x11f4:0x2064);
        s.settings.ignoreLockerCodes=true;
        s.press(SDL_SCANCODE_E);
        check(s.items.modal() && s.items.interfaceState()->screen==screen,"Locker bypass did not open contents");
        s.press(SDL_SCANCODE_BACKSPACE);
        s.settings.ignoreLockerCodes=false;
        s.press(SDL_SCANCODE_E);
        check(s.items.modal() && s.items.interfaceState()->screen==Screen::Code,"Bypass granted a zone authorization");
        s.code();
        s.press(SDL_SCANCODE_BACKSPACE);
        s.settings.ignoreLockerCodes=true;
        s.press(SDL_SCANCODE_E); s.press(SDL_SCANCODE_BACKSPACE);
        s.settings.ignoreLockerCodes=false;
        s.press(SDL_SCANCODE_E);
        check(s.items.modal() && s.items.interfaceState()->screen==screen,"Toggle revoked an earned authorization");
    }
    for (const auto& [type,screen] : {std::pair{0x3606,Screen::Code},std::pair{0x3508,Screen::Cards},
            std::pair{0x3308,Screen::Cards},std::pair{0x3422,Screen::Cards},std::pair{0x3002,Screen::Cards}}) {
        Session s(type,type==0x3308?0x0107:1); // Reader targets the fixture's locked door 7.
        s.settings.ignoreLockerCodes=true;
        s.press(SDL_SCANCODE_E);
        check(s.items.modal() && s.items.interfaceState()->screen==screen,"Locker bypass affected another panel");
    }
}
void lockerInteraction(const std::filesystem::path& directory, const std::filesystem::path& lab)
{
    using interaction::Phase;
    using interaction::Screen;
    std::filesystem::create_directories(directory);
    const auto path=directory/"settings.ini";
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");
    const extremis_test::SdlSession videoSession(SDL_INIT_VIDEO);
    vortex::presentation::Display display;
    extremis_test::checkSdl(display.open({"Locker interaction", 640, 400, 0}, extremis_test::softwareRenderer));
    const auto handles = display.handles();
    const auto toggleInPause=[&](UserSettings& settings) {
        SDL_Event event{};
        event.type=SDL_EVENT_WINDOW_FOCUS_GAINED;
        event.window.windowID=SDL_GetWindowID(handles.window);
        extremis_test::checkSdl(SDL_PushEvent(&event));
        const auto key=[&](SDL_Scancode code) {
            SDL_Event e{}; e.type=SDL_EVENT_KEY_DOWN; e.key.windowID=SDL_GetWindowID(handles.window);
            e.key.scancode=code; extremis_test::checkSdl(SDL_PushEvent(&e));
        };
        for(int i=0;i<3;++i) key(SDL_SCANCODE_DOWN); // Pause → Options
        key(SDL_SCANCODE_RETURN);
        for(int i=0;i<4;++i) key(SDL_SCANCODE_DOWN); // Options → Gameplay
        key(SDL_SCANCODE_RETURN);
        key(SDL_SCANCODE_RETURN); // Ignore locker codes
        for(int i=0;i<3;++i) key(SDL_SCANCODE_ESCAPE);
        extremis_test::checkSdl(extremis_test::pushQuit()); // Stop if the menu fails to resume.
        check(showPortMenu(handles.window, handles.renderer, {}, true, settings, path).choice==PortMenuChoice::Resume,
              "Pause menu did not resume the game");
        SDL_FlushEvent(SDL_EVENT_QUIT);
    };
    auto resources=lab.empty()?fixture():interaction::load(lab.parent_path()/"DATA");
    const interaction::Renderer original(resources);
    // Change just the keypad background. Any visible part of it must change the frame.
    for(auto& index:resources.keyboard[0].indices) index=index==0?102:0;
    const interaction::Renderer marked(std::move(resources));
    std::vector<std::uint32_t> pixels(64000), comparison(64000);
    const auto keypadVisible=[&](const interaction::State& state) {
        std::fill(pixels.begin(),pixels.end(),0);
        comparison=pixels;
        check(original.draw(pixels,state) && marked.draw(comparison,state),"Locker frame failed to render");
        return pixels!=comparison;
    };
    for (bool weapon : {false,true}) {
        const auto type=weapon?0x3104:0x3205, contents=weapon?0x11f4:0x2064;
        UserSettings initial;
        initial.ignoreLockerCodes=true;
        check(saveUserSettings(path,initial),"Cannot prepare enabled locker preference");
        Session s(type,contents);
        s.settings=loadUserSettings(path);
        check(s.settings.ignoreLockerCodes,"Session did not load the enabled locker preference");
        if (!lab.empty()) {
            s.level=game_lab::loadLevel(lab,0).level;
            const auto wall=weapon?6u:8u; // C200 sector 8, adjacent weapon and supply lockers.
            check(s.level.sectors.at(8).walls.at(wall).type==type,"Expected a stock C200 locker");
            const items::World world(s.level);
            const auto panel=std::find_if(world.panels().begin(),world.panels().end(),
                [&](const auto& p){return p.sector==8 && p.wall==wall;});
            check(panel!=world.panels().end() && panel->contents==contents,"Stock locker contents differ");
            const auto& a=panel->face.a; const auto& b=panel->face.b;
            const double dx=b.x-a.x, dy=b.y-a.y, length=std::hypot(dx,dy);
            check(length > 0, "Degenerate locker panel");
            s.camera={(a.x+b.x)/2+50*dy/length,(a.y+b.y)/2-50*dx/length,std::atan2(dx,-dy)};
            s.camera.sector=8;
            s.obstacles=collision::staticWorld(s.level); s.doors=doors::closedDoors(s.level);
            s.control.resetLevel(); s.obstacles=s.control.movementWorld();
            s.items.load(s.level);
        }
        for (int visit=0;visit<3;++visit) {
            const bool enabled=visit!=1;
            if (visit) toggleInPause(s.settings);
            check(s.settings.ignoreLockerCodes==enabled,"Pause preference did not reach the resumed session");
            check(!s.items.modal(),"Changing preference opened a locker");
            s.tap(SDL_SCANCODE_E); // Advance the remaining frames without pressing another key.
            std::vector<Phase> phases;
            for(unsigned i=0;i<600;++i) {
                const auto* state=s.items.interfaceState();
                check(state && state->contents==contents,"Interact did not open the selected locker");
                check(state->screen==(enabled?(weapon?Screen::Weapon:Screen::Supply):Screen::Code),
                      "Incorrect locker screen during opening");
                if(enabled) check(!keypadVisible(*state),"Bypassed locker rendered the code keypad");
                if(phases.empty() || phases.back()!=state->phase) phases.push_back(state->phase);
                if(state->phase==Phase::Ready) {
                    if(!enabled) check(!state->codeAccepted && keypadVisible(*state),
                                       "Unauthorized locker did not wait at the visible keypad");
                    break;
                }
                s.tick();
            }
            const std::vector<Phase> expected=enabled?
                std::vector<Phase>{Phase::PanelSlide,Phase::PanelZoom,Phase::Shutters,
                                   Phase::ContentExpand,Phase::ContentMove,Phase::ContentReveal,Phase::Ready}:
                std::vector<Phase>{Phase::Opening,Phase::HandIn,Phase::Ready};
            check(phases==expected,"Locker did not complete its expected sequence");
            if(!enabled) {
                for(unsigned i=0;i<160;++i) s.tick();
                check(s.items.modal() && s.items.interfaceState()->screen==Screen::Code &&
                      s.items.interfaceState()->phase==Phase::Ready,"Keypad advanced without a code");
            }
            check(s.player.hudState().injectors==0 && s.player.inventory().weapon()==0,
                  "Opening the locker transferred its contents");
            s.press(SDL_SCANCODE_BACKSPACE);
        }
        // The normal transition still pushes a real keypad off the screen.
        toggleInPause(s.settings);
        s.press(SDL_SCANCODE_E);
        s.code("IJEKAH");
        s.press(SDL_SCANCODE_BACKSPACE);
        s.tap(SDL_SCANCODE_E);
        for(unsigned i=0;i<200 && s.items.modal() && s.items.interfaceState()->phase!=Phase::PanelSlide;++i)
            s.tick();
        const auto* accepted=s.items.interfaceState();
        check(accepted && accepted->codeAccepted && accepted->phase==Phase::PanelSlide &&
              keypadVisible(*accepted),"Earned zone authorization lost its normal keypad transition");
    }
    std::cout<<"Supply and weapon lockers: loaded ON, paused OFF, paused ON; rendered frames verified.\n";
}
void flows()
{
    Session s;
    s.player.vitals().applyDamage(250); // Test fixture, not a newly invented attack.
    s.press(SDL_SCANCODE_E);
    check(s.items.modal() && s.player.hudState().injectors==0,"Open action transferred injector");
    s.press(SDL_SCANCODE_Z); s.press(SDL_SCANCODE_X); s.press(SDL_SCANCODE_E);
    check(s.items.interfaceState()->screen==interaction::Screen::Code,"Gameplay key leaked into modal");
    s.code("AAAAAA");
    check(s.items.interfaceState()->notice=="WRONG CODE!!..." && s.player.hudState().injectors==0,
          "Incorrect zone code bypassed supply access");
    s.press(SDL_SCANCODE_ESCAPE); check(!s.items.modal(),"Cancel did not close code panel");
    s.press(SDL_SCANCODE_E); s.code();
    check(s.items.interfaceState()->screen==interaction::Screen::Supply,"Canonical C200 code not accepted");
    s.press(SDL_SCANCODE_RIGHT); s.press(SDL_SCANCODE_SPACE);
    check(!s.items.modal() && s.player.hudState().injectors==0,"No option consumed an object");
    s.press(SDL_SCANCODE_E);
    check(s.items.interfaceState()->screen==interaction::Screen::Supply,"Zone authorization not persistent");
    s.press(SDL_SCANCODE_SPACE);
    check(!s.items.modal() && s.player.inventory().injectors()[0]==100,"Yes did not transfer once");
    check(s.player.vitals().health()==750,"Storing injector healed automatically");
    s.press(SDL_SCANCODE_E);
    check(s.items.modal() && s.items.interfaceState()->contents == player::emptyPanel &&
          s.items.interfaceState()->selection == 1, "Empty supply locker did not offer safe deposit");
    s.press(SDL_SCANCODE_E);
    check(!s.items.modal() && s.player.inventory().injectors()[0] == 100, "Default action deposited injector");
    s.player.vitals().applyDamage(500); s.press(SDL_SCANCODE_Z);
    check(s.player.vitals().health()==1000 && s.player.inventory().injectors()[0]==0,
          "Modal injector pickup disconnected real Vitals recovery");
    Session weapon(0x3104,0x11f4); weapon.press(SDL_SCANCODE_E); weapon.code();
    check(weapon.player.inventory().weapon()==0,"Weapon equipped before confirmation");
    weapon.press(SDL_SCANCODE_SPACE);
    check(weapon.player.inventory().weapon()==1,"Weapon confirmation failed");
    weapon.press(SDL_SCANCODE_E);
    check(weapon.items.interfaceState()->contents==0x01f4,"Weapon cabinet lost deposited weapon/ammunition");
    weapon.press(SDL_SCANCODE_ESCAPE);
    check(weapon.player.inventory().weapon()==1,"Cancel exchanged weapon");
    Session bottle(0x3205,0x1708); // Verified bottle branch; no invented placement in real level 1.
    bottle.player.vitals().update(60,true);
    const auto oxygen=bottle.player.vitals().oxygen();
    bottle.press(SDL_SCANCODE_E); bottle.code(); bottle.press(SDL_SCANCODE_SPACE);
    check(bottle.player.inventory().oxygenReserve()==288000 && bottle.player.vitals().oxygen()==oxygen,
          "Bottle modal restored oxygen immediately instead of storing reserve");
    bottle.press(SDL_SCANCODE_X);
    check(bottle.player.vitals().oxygen()==288000 && bottle.player.inventory().oxygenReserve()==oxygen,
          "Modal bottle pickup duplicated or disconnected the real oxygen exchange");
}
void selectionRegressions()
{
    for (auto type:{0x3205,0x3104}) {
        Session s(std::uint16_t(type),type==0x3205?0x2064:0x11f4);
        s.press(SDL_SCANCODE_E); s.code();
        check(s.items.interfaceState()->selection==0,"Initial selection must be Yes");
        s.press(SDL_SCANCODE_LEFT); check(s.items.interfaceState()->selection==0,"Left from Yes wrapped");
        s.press(SDL_SCANCODE_RIGHT); check(s.items.interfaceState()->selection==1,"Right must select No");
        s.press(SDL_SCANCODE_RIGHT); check(s.items.interfaceState()->selection==1,"Right from No wrapped");
        s.press(SDL_SCANCODE_LEFT); check(s.items.interfaceState()->selection==0,"Left must select Yes");
        s.press(SDL_SCANCODE_RIGHT); s.press(SDL_SCANCODE_SPACE);
        check(!s.items.modal() && s.player.inventory().injectors()[0]==-1 && s.player.inventory().weapon()==0,
              "No mutated inventory");
        s.press(SDL_SCANCODE_E); check(s.items.interfaceState()->selection==0,"Reopen did not reset selection");
        s.press(SDL_SCANCODE_ESCAPE); s.press(SDL_SCANCODE_E); s.press(SDL_SCANCODE_SPACE);
        SDL_Event repeat{}; repeat.type=SDL_EVENT_KEY_DOWN; repeat.key.windowID=17;
        repeat.key.scancode=SDL_SCANCODE_SPACE; repeat.key.repeat=true;
        s.items.handleEvent(repeat,17); s.tick();
        check(!s.items.modal(),"Repeated confirmation reopened modal");
        if(type==0x3205) check(s.player.inventory().injectors()==std::array<int,2>{100,-1},"Pickup duplicated");
        else check(s.player.inventory().weapon()==1,"Yes failed weapon exchange");
    }
    auto r=fixture();
    for (auto* bank:{&r.supplies,&r.weapons}) {
        (*bank)[13]={60,45,0,0,std::vector<std::uint8_t>(60*45,0)};
        (*bank)[13].indices[36*60+15]=221; (*bank)[13].indices[36*60+42]=221;
    }
    r.keyboard[7]={21,20,20,19,std::vector<std::uint8_t>(420,8)};
    const interaction::Renderer renderer(r);
    std::vector<std::uint32_t> pixels(320*200);
    for(auto screen:{interaction::Screen::Supply,interaction::Screen::Weapon}) {
        interaction::State state; state.screen=screen; state.contents=0x2064;
        for(unsigned choice=0;choice<2;++choice) {
            state.selection=choice; renderer.draw(pixels,state);
            check(pixels[96*320+90]==color(choice?15:221) && pixels[96*320+117]==color(choice?221:16),
                  "Bright Yes/No disagrees with logical selection");
        }
    }
    for(unsigned key=0;key<14;++key) {
        interaction::State state; state.selection=key; renderer.draw(pixels,state);
        const int x=70+15*int(key%7)+42-20, y=70+17*int(key/7)+9-19;
        check(pixels[y*320+x]==color(8),"Finger pivot not subtracted at selected key");
        check(pixels[124*320+257]!=color(8),"Finger escaped clipping window");
    }
    interaction::State cards; cards.screen=interaction::Screen::Cards; cards.cards={1,0x1001,0x2001};
    cards.notice="Incompatible card type"; renderer.draw(pixels,cards);
    check(std::all_of(pixels.begin()+157*320+72,pixels.begin()+157*320+248,
                     [](auto p){return p==color(254);}),"Rejection overlaps card menu rows");
}
void detectorInventory()
{
    using Mode=player::BatteryMode;
    Session s;
    s.press(SDL_SCANCODE_I); s.press(SDL_SCANCODE_E);
    check(!s.items.interfaceState()->inventoryUse,"Absent battery opened selector");
    s.press(SDL_SCANCODE_I);
    std::uint16_t battery=900;
    s.player.inventory().takeSupply(battery);
    const auto mode=[&](unsigned selection, Mode expected) {
        s.press(SDL_SCANCODE_I); s.press(SDL_SCANCODE_E);
        check(s.items.interfaceState()->inventoryUse,"Battery section did not open the selector");
        for (unsigned option=0;option<selection;++option) s.press(SDL_SCANCODE_DOWN);
        s.press(SDL_SCANCODE_E);
        check(!s.items.modal() && s.player.inventory().batteryMode()==expected &&
              s.player.inventory().batteryCharge()==144000,"Battery choice did not preserve charge or close");
    };
    mode(0,Mode::Radar);
    mode(1,Mode::Optics);
    check(s.player.hudState().batteryInUse && !s.player.inventory().detectorEnabled(),"Optics HUD or radar exclusion");
    mode(2,Mode::Optics);
    mode(1,Mode::Radar);
    mode(0,Mode::Off);
    mode(1,Mode::Optics);
    mode(0,Mode::Off);
}

void batteryCabinet()
{
    using Mode=player::BatteryMode;
    Session s(0x3205,900);
    std::uint16_t used=450;
    s.player.inventory().takeSupply(used);
    s.player.inventory().setBatteryMode(Mode::Optics);
    s.player.inventory().updateBattery(159);
    const auto open=[&] {
        s.press(SDL_SCANCODE_E);
        check(s.items.interfaceState(),"Battery cabinet did not open");
        if (s.items.interfaceState()->screen==interaction::Screen::Code) s.code();
        s.press(SDL_SCANCODE_E);
        check(s.items.interfaceState() && s.items.interfaceState()->replacing,
              "Charged battery did not open the replacement selector");
    };
    open();
    s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_E);
    s.items.storePanelContents(s.level);
    check(s.player.inventory().batteryCharge()==71841 && s.level.sectors[0].walls[0].extra==900,
          "Keeping a battery changed its charge or the cabinet");
    open();
    s.press(SDL_SCANCODE_E);
    s.items.storePanelContents(s.level);
    check(s.player.inventory().batteryCharge()==144000 && s.player.inventory().batteryMode()==Mode::Optics &&
          s.level.sectors[0].walls[0].extra==449,"Battery exchange changed mode or stored the wrong charge");
    s.items.load(s.level);
    check(s.player.inventory().batteryMode()==Mode::Optics &&
          s.player.inventory().batteryCharge()==144000,"Reloading cabinet contents reset the live device");
}

void bombInventory()
{
    Session s;
    s.camera.sector = 0;
    SDL_Event key{};
    key.type=SDL_EVENT_KEY_DOWN; key.key.windowID=17; key.key.scancode=SDL_SCANCODE_I;
    s.items.handleEvent(key,17);
    s.items.update(&s.camera,true,s.obstacles,s.player,s.audio,&s.control,1.0/70.0,true);
    check(!s.items.modal(),"Inventory opened near connected enemy");
    key.type=SDL_EVENT_KEY_UP; s.items.handleEvent(key,17);
    s.press(SDL_SCANCODE_I);
    for (int i=0;i<4;++i) s.press(SDL_SCANCODE_DOWN);
    s.press(SDL_SCANCODE_E);
    check(!s.items.interfaceState()->inventoryUse && !s.items.takeBombPlacement(),"Empty bomb slot offered placement");
    s.press(SDL_SCANCODE_I);
    std::uint16_t contents=0x6064;
    s.player.inventory().takeSupply(contents);
    s.press(SDL_SCANCODE_I);
    for (int i=0;i<4;++i) s.press(SDL_SCANCODE_DOWN);
    s.press(SDL_SCANCODE_E);
    check(s.items.interfaceState()->inventoryUse,"Bomb confirmation missing");
    s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_E);
    check(s.player.inventory().mine()==100 && !s.items.takeBombPlacement(),"Declining placement consumed bomb");
    s.press(SDL_SCANCODE_E); s.press(SDL_SCANCODE_E);
    check(!s.items.modal() && s.player.inventory().mine()==-1 && s.items.takeBombPlacement() &&
          !s.items.takeBombPlacement(),"Placement did not consume one bomb and resume play exactly once");
}
void inventoryAndElevator()
{
    Session s;
    std::uint16_t injector=0x2064, card=0x4001;
    s.player.inventory().takeSupply(injector); s.player.inventory().takeSupply(card);
    s.player.vitals().applyDamage(500);
    s.player.postMessage(messages::Id::PortalLocked);
    s.press(SDL_SCANCODE_I);
    check(s.player.hudState().messages[0].empty(),"Inventory retained stale HUD message");
    check(s.items.modal() && s.items.interfaceState()->screen==interaction::Screen::Inventory,
          "Original I binding did not open inventory");
    s.press(SDL_SCANCODE_E); s.press(SDL_SCANCODE_Z);
    check(s.player.vitals().health()==500,"Gameplay use leaked into inventory");
    s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_SPACE);
    check(s.items.interfaceState()->inventoryUse,"Injector action confirmation missing");
    s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_SPACE);
    check(s.player.vitals().health()==500,"Do not use consumed injector");
    s.press(SDL_SCANCODE_SPACE); s.press(SDL_SCANCODE_SPACE);
    check(s.player.vitals().health()==1000 && s.player.inventory().injectors()[0]==0,
          "Inventory did not use existing consumable effect");
    s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_SPACE);
    check(s.player.inventory().cards()[0]==0x1001,"General inventory used security card on world");
    s.press(SDL_SCANCODE_ESCAPE); s.press(SDL_SCANCODE_I);
    check(s.items.interfaceState()->selection==0 && s.items.interfaceState()->injectors[0]==0,
          "Inventory reopen lost state or category reset");
    s.press(SDL_SCANCODE_ESCAPE);
    injector=0x2064; s.player.inventory().takeSupply(injector);
    injector=0x2064; s.player.inventory().takeSupply(injector);
    s.press(SDL_SCANCODE_I); s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_DOWN);
    s.press(SDL_SCANCODE_SPACE);
    const auto* panel = s.items.interfaceState();
    check(panel && !panel->inventoryUse && !panel->consumable && panel->phase == interaction::Phase::Ready &&
          panel->injectors == std::array<int,2>{100,100} && panel->injectors == s.player.inventory().injectors(),
          "Full health offered an injector or changed the inventory");
    s.player.vitals().applyDamage(1);
    s.press(SDL_SCANCODE_SPACE); s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_SPACE);
    check(s.player.inventory().injectors()==std::array<int,2>{100,0},"Selected injector-2 consumed injector-1");
    s.press(SDL_SCANCODE_ESCAPE);
    Session lift(0x3002,1); lift.press(SDL_SCANCODE_E);
    check(lift.items.interfaceState()->notice=="No elevator card","Elevator missing E-card restriction");
    lift.press(SDL_SCANCODE_SPACE); check(!lift.items.modal(),"No-card elevator exit failed");
    card=0x3001; lift.player.inventory().takeSupply(card); lift.press(SDL_SCANCODE_E);
    lift.press(SDL_SCANCODE_SPACE);
    check(lift.items.interfaceState()->screen==interaction::Screen::Elevator,"E001 failed elevator access");
    lift.press(SDL_SCANCODE_UP); lift.press(SDL_SCANCODE_SPACE);
    const auto travel=lift.items.takeTravel();
    check(travel && travel->zone==1 && travel->arrival.sector==0 &&
          travel->arrival.x==300 && travel->arrival.y==280 && travel->arrival.angle==540 &&
          lift.player.inventory().cards()[0]==1 && travel->elevator &&
          travel->elevator->sourceFloor==2 && travel->elevator->destinationFloor==1,
          "Pending level transition consumed E001 or lost floor direction");
    check(!lift.items.modal() && !lift.items.takeTravel(),"Elevator request was not consumed");
}
void originalTravel()
{
    using namespace interaction::original;
    check(!route(25,0) && !route(0,4),"Invalid elevator/row accepted");
    check(!admitted(*route(2,2),9,1,14),"E009 enabled nonexistent route");
    check(admitted(*route(2,1),2,1,14),"Current destination requires a listed permission");
    check(!admitted(*route(2,0),2,1,14),"E002 authorized A002");
    check(admitted(*route(2,0),9,1,14),"E009 did not bypass destination filter");
    check(!admitted(*route(2,0),0,1,14) && !admitted(*route(2,0),10,1,14),
          "Invalid E-card identifier accepted");
    const ItemSession::Travel restart{0, {0, 300, 320, 180}};
    check(!restart.elevator,"Restart unexpectedly requests a cinematic");
    for (unsigned index=0;index<lifts.size();++index) for(const auto& source:lifts[index].routes)
    for (unsigned row=0;row<4;++row) {
        const auto* destinationRoute = route(index, row);
        check(destinationRoute != nullptr, "Missing elevator row");
        const auto& r = *destinationRoute;
        if (!r.exists || !source.exists) continue;
        Session s(0x3002,std::uint16_t(index));
        const auto panel=s.level.sectors[*s.camera.sector];
        s.level.sectors.clear();s.level.sectors.resize(source.sector+1);
        s.level.sectors[source.sector]=panel;s.level.zoneIndex=source.zone;s.camera.sector=source.sector;
        s.items.load(s.level);
        s.player.vitals().applyDamage(123);s.player.vitals().update(12,true);
        std::uint16_t supply=0x2064;s.player.inventory().takeSupply(supply);
        supply=0x1064;s.player.inventory().takeSupply(supply);
        std::uint16_t card=0x3009; s.player.inventory().takeSupply(card);
        const auto before=s.carried();const auto beforeCamera=s.camera;
        s.press(SDL_SCANCODE_E); s.press(SDL_SCANCODE_SPACE);
        for(unsigned i=0;i<row;++i) s.press(SDL_SCANCODE_UP);
        s.press(SDL_SCANCODE_SPACE);
        const auto travel=s.items.takeTravel();
        check(s.carried()==before && s.camera.x==beforeCamera.x && s.camera.y==beforeCamera.y &&
              s.camera.sector==beforeCamera.sector,"Request mutated state before presentation/commit");
        if(r.zone==s.level.zoneIndex && r.sector==s.camera.sector) {
            check(!travel && !s.items.modal(),"Current destination must dismiss without transfer");
            continue;
        }
        const auto& routes = lifts[index].routes;
        const auto origin = std::find_if(routes.begin(), routes.end(), [&](const auto& from) {
            return from.exists && from.zone == s.level.zoneIndex && from.sector == s.camera.sector;
        });
        check(origin != routes.end(), "Missing origin in elevator table");
        check(travel && travel->elevator && travel->elevator->lift==index &&
              travel->elevator->destinationFloor==r.floor &&
              travel->elevator->sourceFloor==origin->floor &&
              travel->zone==r.zone && travel->arrival.sector==r.sector &&
              travel->arrival.x==lifts[index].x && travel->arrival.y==lifts[index].y &&
              travel->arrival.angle==lifts[index].angle,"Table route not reachable from interface");
        auto destination=s.level;destination.zoneIndex=travel->zone;destination.playerStart=travel->arrival;
        s.items.load(destination);
        check(s.carried()==before,"Destination item load reset vitals or inventory");
    }
    interaction::Renderer renderer(fixture());
    interaction::State menu; menu.screen=interaction::Screen::Elevator;
    menu.elevatorIndex=2; menu.elevatorZone=1; menu.elevatorSector=14; menu.useSelection=1;
    std::vector<std::uint32_t> pixels(320*200);
    renderer.draw(pixels,menu);
    check(pixels[79*320+142]==color(2) && pixels[63*320+142]==color(4),
          "A002 or current B101 marker missing from shared table menu");
    menu.useSelection=2; renderer.draw(pixels,menu);
    check(pixels[79*320+142]==color(1) && pixels[63*320+142]==color(4),
          "Menu permissions disagree with current-destination exception");
    Session next(0x3002,2); next.level.zoneIndex=1; next.items.load(next.level);
    std::uint16_t card=0x3001; next.player.inventory().takeSupply(card);
    next.press(SDL_SCANCODE_E); next.press(SDL_SCANCODE_SPACE); next.press(SDL_SCANCODE_SPACE);
    auto travel=next.items.takeTravel();
    check(travel && travel->zone==2 && travel->arrival.sector==0 &&
          travel->arrival.x==300 && travel->arrival.y==280 && travel->arrival.angle==540 &&
          next.player.inventory().cards()[0]==1,"Level 2 to 3 with E001 failed");
    Session denied(0x3002,2); card=0x3002; denied.player.inventory().takeSupply(card);
    denied.press(SDL_SCANCODE_E); denied.press(SDL_SCANCODE_SPACE); denied.press(SDL_SCANCODE_SPACE);
    check(denied.items.modal() && !denied.items.takeTravel(),"Denied route closed modal or travelled");
    Session code(0x3508,1); code.level.codeTargets={2}; code.items.load(code.level);
    card=0x4001; code.player.inventory().takeSupply(card);
    code.press(SDL_SCANCODE_E); code.press(SDL_SCANCODE_SPACE);
    check(code.items.interfaceState()->notice=="CODE ZONE A002  CJBAIK","A002 code missing");
}
void missingVariants()
{
    // DOS uses CH_OBJ4A[11] for the mine name (0x1985a..0x1986e).
    auto resources=fixture(); const interaction::Renderer renderer(resources);
    interaction::State visual; visual.screen=interaction::Screen::Supply; visual.contents=0x6064;
    std::vector<std::uint32_t> pixels(320*200); renderer.draw(pixels,visual);
    check(pixels[32*320+75]==color(12),"Mine rendered as a card");
    visual.screen=interaction::Screen::Inventory; visual.selection=4; visual.mine=100;
    renderer.draw(pixels,visual);
    check(pixels[60*320+198]==color(23),"Owned mine absent from inventory");
    visual.inventoryUse = true;
    renderer.draw(pixels, visual);
    check(pixels[60*320+198] == color(23), "DAM10 graphic disappeared in the use prompt");
    check(!interaction::hitTest(visual, {160, 149}) && interaction::hitTest(visual, {160, 162}) == 0 &&
          interaction::hitTest(visual, {160, 173}) == 1, "Bomb choices and their hit boxes disagree");
    visual.inventoryUse = false;
    visual.mine = -1;
    renderer.draw(pixels, visual);
    check(pixels[60*320+198] == color(16), "Absent bomb silhouette missing");
    Session mine(0x3205,0x6064);
    mine.press(SDL_SCANCODE_E); mine.code();
    check(mine.items.modal() && mine.items.interfaceState()->screen==interaction::Screen::Supply,
          "Mine cabinet was filtered out");
    mine.press(SDL_SCANCODE_E);
    check(mine.player.inventory().mine()==100,"Mine was not transferred into original fixed slot");
    mine.press(SDL_SCANCODE_E);
    check(mine.items.modal() && mine.items.interfaceState()->contents == player::emptyPanel,
          "Mine regenerated in empty cabinet");
    mine.press(SDL_SCANCODE_BACKSPACE);
    mine.items.load(mine.level); mine.press(SDL_SCANCODE_E);
    check(mine.items.interfaceState()->screen==interaction::Screen::Supply,
          "Reloaded cabinet requested the zone code again");
    mine.press(SDL_SCANCODE_E);
    check(mine.items.interfaceState()->notice=="ALREADY HAVE A MINE" &&
          mine.items.interfaceState()->contents==0x6064,"Full mine slot consumed cabinet");
    for(std::uint16_t contents:{0x0384,0x1384,0x2064}) {
        Session full(0x3205,contents);
        auto held=contents; full.player.inventory().takeSupply(held);
        if((contents>>12)==2) { held=contents; full.player.inventory().takeSupply(held); }
        const auto battery=full.player.inventory().batteryCharge();
        const auto oxygen=full.player.inventory().oxygenReserve();
        const auto injectors=full.player.inventory().injectors();
        full.press(SDL_SCANCODE_E); full.code(); full.press(SDL_SCANCODE_E);
        check(full.items.modal() && full.items.interfaceState()->contents==contents &&
              full.player.inventory().batteryCharge()==battery && full.player.inventory().oxygenReserve()==oxygen &&
              full.player.inventory().injectors()==injectors,"Full inventory lost a supply");
        full.press(SDL_SCANCODE_ESCAPE); full.press(SDL_SCANCODE_E);
        check(full.items.interfaceState()->contents==contents,"Full inventory consumed world contents");
    }
    Session empty(0x3205,0xffff); empty.press(SDL_SCANCODE_E);
    check(!empty.items.modal() && empty.player.hudState().messages[0]=="THIS COMPARTMENT IS EMPTY!",
          "Initially empty cabinet disappeared from interaction detection");
    Session n(0x3422,0x0101);
    std::uint16_t card=0x4001; n.player.inventory().takeSupply(card);
    card=0x5002; n.player.inventory().takeSupply(card);
    card=0x5001; n.player.inventory().takeSupply(card);
    n.press(SDL_SCANCODE_E); n.press(SDL_SCANCODE_E);
    check(n.items.interfaceState()->notice=="Incompatible card type","N reader accepted C card");
    n.press(SDL_SCANCODE_DOWN); n.press(SDL_SCANCODE_E);
    check(n.items.interfaceState()->notice=="IMPOSSIBLE TO DEACTIVATE THE SECURITY",
          "N reader accepted wrong identifier");
    n.press(SDL_SCANCODE_ESCAPE); n.press(SDL_SCANCODE_E);
    n.press(SDL_SCANCODE_DOWN); n.press(SDL_SCANCODE_DOWN); n.press(SDL_SCANCODE_E);
    check(!n.items.modal() && n.player.inventory().cards()[2]==0x2001 && n.level.connectionStates[7]==0x400,
          "N reader consumed card or altered a door");
    n.items.load(n.level); n.press(SDL_SCANCODE_E);
    check(!n.items.modal(),"Disabled N security lost state on level return");
    n.items.resetPlans(); n.press(SDL_SCANCODE_E);
    check(n.items.modal(),"New game retained disabled N security");
}
void destructionReaders()
{
    Session s(0x3422,0x0101);s.level.zoneIndex=21;s.items.load(s.level);
    check(!s.items.securitiesComplete() && s.items.selfDestruction().remaining()==48000,"Initial destruction state");
    // Visiting every zone, including Debug-equivalent loads, cannot arm the event.
    for(unsigned zone=0;zone<30;++zone) {
        s.level.zoneIndex=zone;s.items.load(s.level);
        check(!s.items.updateSelfDestruction(65535,true) && s.items.selfDestruction().remaining()==48000,
              "Level load activated self-destruction");
    }
    s.level.zoneIndex=21;
    for(unsigned id=1;id<=16;++id) {
        const unsigned required=(id-1)/4+1;
        s.level.sectors[0].walls[0].extra=std::uint16_t((required<<8)|id);
        s.items.load(s.level);s.player=SurvivalSession{};
        std::uint16_t wrong=0x5005;s.player.inventory().takeSupply(wrong);
        s.press(SDL_SCANCODE_E);s.press(SDL_SCANCODE_E);
        check(!s.items.securitiesComplete(),"Wrong card completed security set");
        s.press(SDL_SCANCODE_ESCAPE);
        std::uint16_t card=std::uint16_t(0x5000|required);s.player.inventory().replaceCard(card,0);
        s.press(SDL_SCANCODE_E);s.press(SDL_SCANCODE_E);
        check(!s.items.modal() && s.player.inventory().cards()[0]==int(0x2000|required),"Security acceptance/retained card");
        // Repeating the same reader must not complete missing distinct conditions.
        s.press(SDL_SCANCODE_E);check(!s.items.modal(),"Repeated disabled reader reopened");
        check(s.items.securitiesComplete()==(id==16) && s.items.selfDestruction().active()==(id==16),
              "Activation before all sixteen unique securities");
        if(id<16) s.items.updateSelfDestruction(65535,true);
        check(s.items.selfDestruction().remaining()==48000,"Premature timer decrement");
    }
    check(!s.items.updateSelfDestruction(100,true) && s.items.selfDestruction().remaining()==47900,"Timer progress");
    s.press(SDL_SCANCODE_I);
    s.items.updateSelfDestruction(65535,true);
    check(s.items.selfDestruction().remaining()==47900,"Inventory failed to suspend countdown");
    s.press(SDL_SCANCODE_I);
    s.items.updateSelfDestruction(65535,false);
    check(s.items.selfDestruction().remaining()==47900,"Simulation pause failed");
    s.level.zoneIndex=20;s.items.load(s.level);s.items.updateSelfDestruction(65535,true);
    check(s.items.securitiesComplete() && s.items.selfDestruction().expired(),"Active countdown did not persist outside level22");
    // Reset, then re-arm through the same readers for the exact-zero boundary.
    s.items.resetPlans();s.level.zoneIndex=21;
    for(unsigned id=1;id<=16;++id) {
        const unsigned required=(id-1)/4+1;
        s.level.sectors[0].walls[0].extra=std::uint16_t((required<<8)|id);s.items.load(s.level);
        std::uint16_t card=std::uint16_t(0x5000|required);s.player.inventory().replaceCard(card,0);
        s.press(SDL_SCANCODE_E);s.press(SDL_SCANCODE_E);
    }
    s.items.updateSelfDestruction(100,true);
    s.level.zoneIndex=21;s.items.load(s.level);
    check(!s.items.updateSelfDestruction(47900,true) && !s.items.selfDestruction().expired(),"Exact zero latched death early");
    check(!s.items.updateSelfDestruction(0,true),"Zero ticks caused expiry");
    check(s.items.updateSelfDestruction(1,true) && s.items.selfDestruction().expired(),"Negative subtraction failed to expire");
    check(!s.items.updateSelfDestruction(65535,true) && s.items.selfDestruction().remaining()==0,"Expiry repeated or underflowed");
    s.items.resetPlans();
    check(!s.items.securitiesComplete() && !s.items.selfDestruction().expired() &&
          s.items.selfDestruction().remaining()==48000,"New game failed to reset event");
}
// One party, starting with the new-game loadout. Move to each panel's test
// pose, but acquire all cards and request all destinations through the UI.
void campaignCards(const char* path)
{
    Session s;
    std::map<unsigned, game_lab::Level> visited;
    const auto enter = [&](unsigned level) {
        const auto snapshot = s.carried();
        auto found = visited.find(level);
        s.level = found == visited.end() ? game_lab::loadLevel(path, level - 1).level : found->second;
        s.items.load(s.level);
        s.obstacles = collision::staticWorld(s.level);
        s.doors = doors::closedDoors(s.level);
        s.control.resetLevel();
        check(s.carried() == snapshot, "Travel changed a carried item");
    };
    const auto store = [&] {
        s.items.storePanelContents(s.level);
        visited.insert_or_assign(s.level.zoneIndex + 1, s.level);
    };
    const auto open = [&](const items::Panel& panel) {
        const double dx = panel.face.b.x - panel.face.a.x, dy = panel.face.b.y - panel.face.a.y;
        const double length = std::hypot(dx, dy);
        s.camera = {(panel.face.a.x + panel.face.b.x) / 2 + 50 * dy / length,
                    (panel.face.a.y + panel.face.b.y) / 2 - 50 * dx / length, std::atan2(dx, -dy)};
        s.camera.sector = panel.sector;
        s.press(SDL_SCANCODE_E);
        check(s.items.modal(), "Campaign panel did not open");
        if (s.items.interfaceState()->screen == interaction::Screen::Code)
            s.code(interaction::original::codes[s.level.zoneIndex].letters);
    };
    const auto select = [&](unsigned slot) {
        for (unsigned i = 0; i < slot; ++i) s.press(SDL_SCANCODE_DOWN);
        s.press(SDL_SCANCODE_E);
    };
    unsigned acquired = 0, doorsOpened = 0, journeys = 0, queries = 0;
    const auto take = [&](int card, unsigned slot) {
        const items::World world(s.level);
        const auto& panels = world.panels();
        const auto found = std::find_if(panels.begin(), panels.end(), [&](const auto& p) {
            return p.storesItems() && !p.weapon && p.contents == card + 0x3000;
        });
        check(found != panels.end(), "Missing stock campaign card");
        auto expected = s.player.inventory().cards();
        const int old = expected[slot];
        expected[slot] = card;
        open(*found);
        s.press(SDL_SCANCODE_E);
        if (old >= 0) select(slot);
        check(!s.items.modal() && s.player.inventory().cards() == expected, "Wrong campaign card");
        s.items.storePanelContents(s.level);
        const auto word = s.level.sectors[found->sector].walls[found->wall].extra;
        check(word == (old < 0 ? player::emptyPanel : 0x3000 + old), "Wrong card returned");
        ++acquired;
    };
    const auto unlock = [&] {
        const items::World world(s.level);
        for (const auto& panel : world.panels()) {
            if (!panel.cardReader && !panel.securityPanel) continue;
            if (panel.cardReader &&
                s.control.useCardReader(panel.contents, {}) == DoorControl::CardResult::AlreadyDisabled) continue;
            const auto& cards = s.player.inventory().cards();
            const auto needed = (panel.securityPanel ? 0x2000 : 0x1000) + (panel.contents >> 8);
            const auto it = std::find(cards.begin(), cards.end(), needed);
            if (it == cards.end()) continue;
            const auto before = s.carried();
            open(panel);
            select(unsigned(it - cards.begin()));
            // Door messages remain in CardResult for their display interval.
            for (int i = 0; i < 250 && s.items.modal(); ++i) s.tick();
            check(!s.items.modal() && s.carried() == before, "Reader rejected or consumed a campaign card");
            if (panel.cardReader) {
                check(s.control.useCardReader(panel.contents, {}) == DoorControl::CardResult::AlreadyDisabled,
                      "Door still locked after correct card");
                ++doorsOpened;
            }
        }
    };
    const auto query = [&] {
        const items::World world(s.level);
        for (const auto& panel : world.panels()) {
            if (!panel.codeReader) continue;
            const auto& cards = s.player.inventory().cards();
            const auto it = std::find(cards.begin(), cards.end(), 0x1000 + (panel.contents & 255));
            check(it != cards.end(), "Missing C card for a campaign terminal");
            const auto before = s.carried();
            open(panel);
            select(unsigned(it - cards.begin()));
            for (const auto target : s.level.codeTargets) {
                check(s.items.modal() && s.items.interfaceState()->screen == interaction::Screen::Codes &&
                      s.items.interfaceState()->codeZone == target, "Wrong page in a campaign enquiry");
                s.press(SDL_SCANCODE_E);
            }
            select(1);
            check(!s.items.modal() && s.carried() == before, "Code enquiry consumed a campaign card");
            ++queries;
        }
    };
    const auto go = [&](unsigned destination) {
        if (!visited.count(s.level.zoneIndex + 1) && s.level.zoneIndex != 20) query();
        using namespace interaction::original;
        const items::World world(s.level);
        for (const auto& panel : world.panels()) {
            if (!panel.elevator) continue;
            for (unsigned row = 0; row < 4; ++row) {
                const auto* stop = route(panel.contents, row);
                if (!stop || !stop->exists || unsigned(stop->zone) + 1 != destination) continue;
                const auto before = s.carried();
                open(panel);
                select(0); // Keep the lift card in the first physical slot.
                for (unsigned i = 0; i < row; ++i) s.press(SDL_SCANCODE_UP);
                s.press(SDL_SCANCODE_E);
                const auto request = s.items.takeTravel();
                check(request && request->zone + 1 == destination && request->arrival.sector == stop->sector &&
                      s.carried() == before, "Lift rejected the acquired E card or changed inventory");
                store();
                enter(destination);
                ++journeys;
                return;
            }
        }
        check(false, "Campaign route has no matching lift");
    };

    enter(1);
    take(1, 0); take(0x1001, 1); unlock();
    go(2); take(0x1002, 2); unlock();
    go(3); go(4); take(2, 0);
    go(5); take(3, 0); take(0x1003, 1); unlock();
    go(6); go(7); go(6); go(8); take(4, 0);
    go(9); go(10); go(11); take(5, 0);
    go(12); go(13); take(0x1004, 2); unlock(); take(6, 0);
    go(14); go(15); take(0x1005, 1);
    go(16); unlock(); take(7, 0);
    go(17); take(0x1006, 2);
    go(18); take(8, 0); go(19); unlock();
    go(20); go(21);
    query(); // Read the level 21 terminal before returning C006.
    take(0x1007, 1); take(0x1008, 2); unlock();
    go(22);
    // Present each door card once, then keep N005 and C011 for the shuttle and arrival.
    take(0x1009, 1); take(0x100a, 2); unlock();
    take(0x100b, 2); unlock();
    take(0x2005, 0);
    for (int id = 1; id <= 4; ++id) {
        take(0x2000 + id, 1);
        unlock();
        check(s.items.completedSecurities() == unsigned(4 * id), "Security lost after returning an N card");
    }
    shuttle::Session flight;
    flight.answer(true, s.player.inventory(), s.items);
    flight.answer(true, s.player.inventory(), s.items);
    const auto travel = flight.complete(StartupCreditsResult::Continue, s.items);
    check(travel && travel->zone == 22, "Acquired N005 and 16 flags failed to board");
    store();
    enter(travel->zone + 1);
    take(9, 0);
    go(24); take(0x100c, 1);
    go(25); unlock(); take(0x100d, 2);
    go(23); unlock();
    go(26); go(27); take(0x100e, 1);
    go(28); unlock(); go(29); go(30);
    store();
    check(visited.size() == 30 && journeys == 30 && acquired == 28 && doorsOpened == 14 && queries == 26,
          "Incomplete campaign inventory route");
}

void allPanelsLab(const char* path)
{
    unsigned count=0, empty=0, disabled=0, cards=0, roundTrips=0;
    std::map<unsigned,unsigned> types, supplies;
    for(unsigned zone=0;zone<30;++zone) {
        const auto level=game_lab::loadLevel(path,zone).level;
        items::World world(level);
        unsigned raw=0, tested=0;
        for(const auto& sector:level.sectors) for(const auto& wall:sector.walls)
            if((wall.type&0xf000)==0x3000) ++raw;
        check(world.panels().size()==raw,"Original interactive wall variant omitted");
        for(std::size_t index=0;index<world.panels().size();++index) {
            const auto& panel=world.panels()[index];
            ++types[level.sectors[panel.sector].walls[panel.wall].type];
            if(panel.elevator) continue; // Routes are covered by originalTravelLab.
            Session s; s.level=level; s.items.load(level);
            s.obstacles=collision::staticWorld(level); s.doors=doors::closedDoors(level);
            const double dx=panel.face.b.x-panel.face.a.x, dy=panel.face.b.y-panel.face.a.y;
            const double length=std::hypot(dx,dy);
            check(length>0,"Degenerate original panel");
            s.camera={(panel.face.a.x+panel.face.b.x)/2+50*dy/length,
                      (panel.face.a.y+panel.face.b.y)/2-50*dx/length,std::atan2(dx,-dy)};
            s.control.resetLevel();
            s.obstacles=s.control.movementWorld();
            check(world.target(s.camera,s.obstacles)==index,"Original panel occluded or unreachable");
            auto away=s.camera;
            away.angle+=std::acos(-1.);
            check(world.target(away,s.obstacles)!=index,"Original panel accepted a backward heading");
            away.x-=100*dy/length;
            away.y+=100*dx/length;
            check(world.target(away,s.obstacles)!=index,"Original panel accepted its unmarked reverse face");
            for(const auto& wall:s.obstacles)
                check(!collision::overlaps(wall,{s.camera.x,s.camera.y},30),"Panel test pose inside collision");
            const auto before=s.carried();
            s.press(SDL_SCANCODE_E); ++tested; ++count;
            if(panel.contents==0xffff && !panel.cardReader && !panel.codeReader && !panel.codePanel && !panel.securityPanel) {
                check(!s.items.modal(),"Empty cabinet opened"); ++empty; continue;
            }
            if(panel.cardReader && s.control.useCardReader(panel.contents,{})==DoorControl::CardResult::AlreadyDisabled) {
                check(!s.items.modal(),"Already disabled door reader opened"); ++disabled; continue;
            }
            check(s.items.modal(),"E did not start original panel interaction");
            check(s.items.interfaceState()->zoneName==interaction::original::codes[zone].zone,
                  "Panel displays another zone's code name");
            check(s.carried()==before,"Opening changed carried items");
            if(panel.cardReader || panel.codeReader || panel.securityPanel) {
                check(s.items.interfaceState()->screen==interaction::Screen::Cards,"Reader skipped selection");
                s.press(SDL_SCANCODE_ESCAPE);
                std::uint16_t card=std::uint16_t((panel.securityPanel?0x5000:0x4000)|
                    (panel.codeReader?(panel.contents&255):(panel.contents>>8)));
                s.player.inventory().takeSupply(card);
                s.press(SDL_SCANCODE_E); s.press(SDL_SCANCODE_E);
                if(panel.codeReader) check(s.items.interfaceState() &&
                    s.items.interfaceState()->screen==interaction::Screen::Codes,"Correct C card rejected");
                else if(panel.cardReader) check(s.control.useCardReader(panel.contents,{})==DoorControl::CardResult::AlreadyDisabled,
                    "Correct C card did not unlock original target");
                else { s.press(SDL_SCANCODE_E); check(!s.items.modal(),"N security did not remain disabled"); }
                continue;
            }
            check(level.accessCode==interaction::codeChecksum(interaction::original::codes[zone].letters),
                  "Zone code catalogue differs from GAME.LAB");
            if(zone<4) {
                s.code(*level.accessCode==0?"BBBBBB":"AAAAAA");
                check(s.items.interfaceState() && !s.items.interfaceState()->codeAccepted &&
                      s.items.interfaceState()->notice=="WRONG CODE!!...","Original zone access bypassed");
                s.press(SDL_SCANCODE_ESCAPE); s.press(SDL_SCANCODE_E);
            }
            s.code(interaction::original::codes[zone].letters);
            if(panel.codePanel) {
                for(unsigned i=0;i<500 && s.items.modal();++i) s.tick();
                check(s.items.planTransferred(),"Original plan transfer failed"); continue;
            }
            const unsigned kind=panel.contents>>12;
            if(!panel.weapon) ++supplies[kind];
            check(s.items.modal() && s.items.interfaceState()->screen==
                (panel.weapon?interaction::Screen::Weapon:interaction::Screen::Supply),"Correct zone code rejected");
            s.press(SDL_SCANCODE_E);
            check(!s.items.modal(),"Original object did not transfer to empty inventory");
            if (!panel.weapon && kind==0)
                check(panel.contents==900 && s.player.inventory().batteryCharge()==144000,
                      "Stock battery did not transfer its LAB charge");
            if(!panel.weapon && kind>=3 && kind<=5) {
                check(s.player.inventory().cards()[0]==int(panel.contents)-0x3000,"Original card was changed or lost");
                ++cards;
            }
            const auto after = s.carried();
            const auto reopen = [&] {
                s.items.storePanelContents(s.level);
                s.items.load(s.level);
                s.press(SDL_SCANCODE_E);
                check(s.items.modal() && s.items.interfaceState()->phase == interaction::Phase::Ready,
                      "Locker did not reopen after storing the level");
                return s.items.interfaceState()->contents;
            };
            const auto returned = panel.weapon ? 500 : player::emptyPanel;
            check(reopen() == returned, "Locker regenerated its original contents");
            if (!panel.weapon) {
                check(s.items.interfaceState()->selection == 1, "Deposit defaulted to yes");
                s.press(SDL_SCANCODE_LEFT);
            }
            s.press(SDL_SCANCODE_BACKSPACE);
            check(reopen() == returned && s.carried() == after, "Cancel changed the locker or inventory");
            if (!panel.weapon) s.press(SDL_SCANCODE_LEFT);
            s.press(SDL_SCANCODE_E);
            check(reopen() == panel.contents && s.carried() == before, "Original item changed when returned");
            s.press(SDL_SCANCODE_E);
            check(!s.items.modal() && reopen() == returned && s.carried() == after,
                  "Second pickup lost or duplicated the item");
            ++roundTrips;
        }
        std::cout<<"Zone "<<zone+1<<": "<<tested<<" non-elevator panels verified.\n";
    }
    check(roundTrips == 166 && cards == 28 && count == 251, "Incomplete campaign sweep");
    check(supplies[0]==12,"Campaign battery cabinet count differs");
    for(const auto& [type,n]:types) std::cout<<"Type "<<std::hex<<type<<std::dec<<": "<<n<<"\n";
    for(const auto& [kind,n]:supplies) std::cout<<"Supply class "<<kind<<": "<<n<<"\n";
    std::cout<<count<<" panels; "<<cards<<" cards transferred; "<<empty<<" empty; "<<disabled<<" disabled readers.\n";
}
void originalTravelLab(const char* path)
{
    using namespace interaction::original;
    std::array<bool,lifts.size()> seen{};
    unsigned destinations=0;
    for(unsigned zone=0;zone<codes.size();++zone) {
        const auto data=game_lab::loadLevel(path,zone);
        for(const auto& sector:data.level.sectors) for(const auto& wall:sector.walls)
            if(wall.type==0x3002) {
                check(wall.extra<lifts.size(),"GAME.LAB references unknown lift"); if(wall.extra<seen.size()) seen[wall.extra]=true;
            }
        for(unsigned index=0;index<lifts.size();++index) for(const auto& r:lifts[index].routes) {
            if(!r.exists || r.zone!=zone) continue;
            check(r.sector<data.level.sectors.size(),"Arrival sector missing");
            const auto& sector=data.level.sectors[r.sector];
            // Elevator cabins need not have enemy navigation polygons. Validate
            // the original arrival against the sector's vertex bounds instead.
            const auto xBounds=std::minmax_element(sector.vertices.begin(),sector.vertices.end(),
                [](const auto& a,const auto& b){return a.x<b.x;});
            const auto yBounds=std::minmax_element(sector.vertices.begin(),sector.vertices.end(),
                [](const auto& a,const auto& b){return a.y<b.y;});
            check(!sector.vertices.empty() && lifts[index].x>=xBounds.first->x &&
                  lifts[index].x<=xBounds.second->x && lifts[index].y>=yBounds.first->y &&
                  lifts[index].y<=yBounds.second->y,"Arrival outside sector bounds");
            check(std::any_of(sector.walls.begin(),sector.walls.end(),[&](const auto& w) {
                return w.type==0x3002 && w.extra==index;
            }),"Destination has no matching elevator panel");
            ++destinations;
        }
    }
    check(std::all_of(seen.begin(),seen.end(),[](bool value){return value;}),"Unreferenced elevator table entry");
    check(destinations==55,"The stock campaign has 55 lift stops");
    std::cout<<"Verified all 30 levels and "<<destinations<<" arrivals against GAME.LAB.\n";
}
void unifiedControls()
{
    for(bool populated:{false,true}) {
        Session s;
        if(populated) {std::uint16_t card=0x4001; s.player.inventory().takeSupply(card);}
        const auto before=s.player.inventory().cards();
        for(int cycle=0;cycle<8;++cycle) {
            s.press(SDL_SCANCODE_I); check(s.items.modal(),"Inventory toggle failed to open");
            s.press(SDL_SCANCODE_S); check(s.items.interfaceState()->selection==1,"S did not navigate inventory");
            s.press(SDL_SCANCODE_W); check(s.items.interfaceState()->selection==0,"W did not navigate inventory");
            s.press(cycle%2?SDL_SCANCODE_I:SDL_SCANCODE_ESCAPE);
            check(!s.items.modal() && s.player.inventory().cards()==before,"Inventory close lost state or trapped player");
        }
        s.press(SDL_SCANCODE_I);
        SDL_Event cancel{}; cancel.type=SDL_EVENT_KEY_DOWN; cancel.key.windowID=17; cancel.key.scancode=SDL_SCANCODE_ESCAPE;
        s.items.handleEvent(cancel,17); s.tick(false);
        check(!s.items.modal(),"Inventory close was discarded during capture/focus transition");
    }
    Session pending;
    SDL_Event queued{};queued.type=SDL_EVENT_KEY_DOWN;queued.key.windowID=17;queued.key.scancode=SDL_SCANCODE_I;
    check(pending.items.handleEvent(queued,17),"Inventory opening was not captured");
    queued.key.scancode=SDL_SCANCODE_ESCAPE;
    check(pending.items.handleEvent(queued,17),"Escape leaked to application exit before inventory update");
    pending.tick();check(!pending.items.modal(),"Canceled pending inventory still opened");
    Session code; code.press(SDL_SCANCODE_E);
    code.press(SDL_SCANCODE_S); code.press(SDL_SCANCODE_D); code.press(SDL_SCANCODE_A); code.press(SDL_SCANCODE_W);
    check(code.items.interfaceState()->selection==0,"WASD code grid directions disagree");
    SDL_Event held{};held.type=SDL_EVENT_KEY_DOWN;held.key.windowID=17;held.key.scancode=SDL_SCANCODE_E;
    code.items.handleEvent(held,17); code.tick();
    code.items.handleEvent(held,17); code.tick(); // Duplicate non-repeat KEY_DOWN without KEY_UP.
    check(code.items.interfaceState()->entered=="A","Held E confirmed twice without a release");
    held.type=SDL_EVENT_KEY_UP;code.items.handleEvent(held,17);
    code.press(SDL_SCANCODE_E);check(code.items.interfaceState()->entered=="AA","Released E failed next press");
    Session opened; opened.items.handleEvent(held,17);
    held.type=SDL_EVENT_KEY_DOWN; opened.items.handleEvent(held,17);opened.tick();
    opened.items.handleEvent(held,17); opened.tick();
    check(opened.items.interfaceState()->entered.empty(),"Opening E also pressed a panel key");
    Session pickup;pickup.press(SDL_SCANCODE_E);pickup.code();
    pickup.press(SDL_SCANCODE_D);check(pickup.items.interfaceState()->selection==1,"D must select No on right");
    pickup.press(SDL_SCANCODE_E);check(pickup.player.inventory().injectors()[0]==-1,"E on No collected object");
    pickup.press(SDL_SCANCODE_E);pickup.press(SDL_SCANCODE_A);pickup.press(SDL_SCANCODE_E);
    check(pickup.player.inventory().injectors()==std::array<int,2>{100,-1},"E on Yes failed or duplicated pickup");
    Session priority;
    priority.doors[0].faces={{{{150,200},{150,0},23},{{150,0},{150,200},33}}};
    priority.press(SDL_SCANCODE_E);
    check(priority.items.modal() && priority.level.connectionStates[7]==0x400,
          "One E opened a panel and also activated a door behind it");
    Session obsolete;obsolete.press(SDL_SCANCODE_G);
    check(!obsolete.items.modal(),"G still owns normal interaction");
}
void cardCountsAndLiftDirections()
{
    for(unsigned count=0;count<=3;++count) {
        Session reader(0x3308,0x0107);
        for(unsigned i=0;i<count;++i) {std::uint16_t card=std::uint16_t((3+i)*4096+1);reader.player.inventory().takeSupply(card);}
        reader.press(SDL_SCANCODE_E);
        const auto* state=reader.items.interfaceState();
        check(state && unsigned(std::count_if(state->cards.begin(),state->cards.end(),[](int c){return c>=0;}))==count,
              "Reader hid one/multiple owned cards");
        if(!count) {check(state->notice=="No security card","Empty reader warning missing");continue;}
        reader.press(SDL_SCANCODE_E);
        check(reader.items.interfaceState()->notice=="Incompatible card type","Single E001 was misreported as absent");
        if(count>1) {
            reader.press(SDL_SCANCODE_S);reader.press(SDL_SCANCODE_E);
            check(reader.level.connectionStates[7]==0,"C001 did not unlock after contextual rejection");
        }
    }
    Session onlyC(0x3308,0x0107);std::uint16_t card=0x4001;onlyC.player.inventory().takeSupply(card);
    onlyC.press(SDL_SCANCODE_E);onlyC.press(SDL_SCANCODE_E);
    check(onlyC.level.connectionStates[7]==0 && onlyC.player.inventory().cards()[0]==0x1001,
          "Exactly one C001 failed door7 or was consumed");
    Session lift(0x3002,1);card=0x3001;lift.player.inventory().takeSupply(card);
    lift.press(SDL_SCANCODE_E);lift.press(SDL_SCANCODE_E);
    for(unsigned row=0;row<4;++row) {
        check(lift.items.interfaceState()->selection==row,"W selected wrong elevator index");
        if(row<3) lift.press(SDL_SCANCODE_W);
    }
    lift.press(SDL_SCANCODE_W);check(lift.items.interfaceState()->selection==3,"Elevator exceeded top limit");
    for(int row=3;row>=0;--row) {
        check(lift.items.interfaceState()->selection==unsigned(row),"S selected wrong elevator index");
        if(row) lift.press(SDL_SCANCODE_S);
    }
    lift.press(SDL_SCANCODE_S);check(lift.items.interfaceState()->selection==0,"Elevator exceeded bottom limit");
    lift.press(SDL_SCANCODE_W);lift.press(SDL_SCANCODE_E);
    const auto travel=lift.items.takeTravel();
    check(travel && travel->zone==1,"Visible B101 row confirmed a different destination");
    auto resources=fixture(); const interaction::Renderer renderer(resources);
    std::vector<std::uint32_t> pixels(320*200);
    for(unsigned row=0;row<4;++row) {
        interaction::State state;state.screen=interaction::Screen::Elevator;state.selection=row;
        renderer.draw(pixels,state);
        check(pixels[(91-16*row)*320+136]==color(7),"Elevator logical index disagrees with hand position");
    }
}
void capacityAndPlan()
{
    Session s(0x3205,0x3002);
    for(std::uint16_t contents:{0x3001,0x4001,0x5001}) s.player.inventory().takeSupply(contents);
    s.press(SDL_SCANCODE_E); s.code(); s.press(SDL_SCANCODE_SPACE);
    check(s.items.interfaceState()->replacing,"Full card pocket did not request replacement choice");
    for(int i=0;i<3;++i) s.press(SDL_SCANCODE_DOWN);
    s.press(SDL_SCANCODE_SPACE);
    check(s.player.inventory().cards()[1]==0x1001,"Exit replaced a card");
    s.press(SDL_SCANCODE_E); s.press(SDL_SCANCODE_SPACE); s.press(SDL_SCANCODE_DOWN);
    s.press(SDL_SCANCODE_SPACE);
    check(s.player.inventory().cards()[1]==2,"Selected card slot not exchanged");
    s.press(SDL_SCANCODE_E);
    check(s.items.interfaceState()->contents==0x4001,"Replaced card not left in cabinet");
    Session plan(0x3606,0); plan.press(SDL_SCANCODE_E); plan.code();
    check(plan.items.interfaceState()->screen==interaction::Screen::Plan,"Initial panel not a plan transfer");
    for(int i=0;i<500 && plan.items.modal();++i) plan.tick();
    check(plan.items.planTransferred() && !plan.items.modal() && plan.player.hudState().injectors==0,
          "Plan transfer invented supply or failed to return to world");
    plan.items.load(plan.level);
    check(plan.items.planTransferred(),"Returning to zone lost transferred plan");
    plan.level.zoneIndex=1; plan.items.load(plan.level);
    check(!plan.items.planTransferred() && plan.items.planTransferred(0),"Plan leaked across zones");
    plan.level.zoneIndex=0; plan.items.load(plan.level);
    check(plan.items.planTransferred(),"Zone permission did not survive return");
    plan.items.resetPlans();
    check(!plan.items.planTransferred(),"New game retained plan-transfer state");
}
void pauseAndFailures()
{
    Session s;
    s.player.update(0,true,s.audio); s.player.update(1,true,s.audio);
    const int before=s.player.vitals().oxygen();
    s.press(SDL_SCANCODE_E);
    for(int i=0;i<3;++i) s.player.update(100,!s.items.modal(),s.audio);
    check(s.player.vitals().oxygen()==before,"Modal time consumed oxygen");
    s.press(SDL_SCANCODE_ESCAPE); s.player.update(100,true,s.audio);
    check(s.player.vitals().oxygen()==before,"Resumed game caught up modal elapsed time");
    s.press(SDL_SCANCODE_E); s.player.vitals().applyDamage(1000); s.tick();
    check(!s.items.modal() && s.player.hudState().injectors==0,"Death left interface active or granted contents");
    Session unavailable; unavailable.items.setAvailable(false); unavailable.press(SDL_SCANCODE_E);
    check(!unavailable.items.modal(),"Missing interface resources allowed invisible modal");
    Session unknown; unknown.level.accessCode.reset(); unknown.items.load(unknown.level);
    unknown.press(SDL_SCANCODE_E); unknown.code();
    check(unknown.items.interfaceState()->screen==interaction::Screen::Code,
          "Missing code data granted arbitrary access");
    Session paused; paused.press(SDL_SCANCODE_E);
    SDL_Event e{};e.type=SDL_EVENT_KEY_DOWN;e.key.windowID=17;e.key.scancode=SDL_SCANCODE_SPACE;
    paused.items.handleEvent(e,17); paused.tick(false); paused.tick();
    check(paused.items.interfaceState()->entered.empty(),"Unfocused confirmation leaked into resume");
    paused.items.handleEvent(e,17);
    SDL_Event focus{}; focus.type=SDL_EVENT_WINDOW_FOCUS_LOST; focus.window.windowID=17;
    paused.items.handleEvent(focus,17); paused.tick();
    check(paused.items.interfaceState()->entered.empty(),"Focus loss/regain leaked queued confirmation");
}
void codeTerminal()
{
    Session s(0x3508,1);
    s.player.postMessage(messages::Id::PortalLocked);
    std::uint16_t card=0x4001; s.player.inventory().takeSupply(card);
    s.press(SDL_SCANCODE_E);
    check(s.player.hudState().messages[0].empty(),"Old security alert remained frozen behind new modal");
    check(s.items.interfaceState()->screen==interaction::Screen::Cards,"Code reader skipped card selection");
    s.press(SDL_SCANCODE_SPACE);
    check(s.items.interfaceState()->screen==interaction::Screen::Codes &&
          s.items.interfaceState()->codeZone==0 && s.items.interfaceState()->notice=="CODE ZONE C200  IJEKAH" && s.level.connectionStates[7]==0x400,
          "Code terminal opened a door or returned invented zone data");
    s.press(SDL_SCANCODE_SPACE);
    check(s.items.interfaceState()->codeZone==1 && s.items.interfaceState()->notice=="CODE ZONE B101  JBHGAD","Original code-target list not browsable");
    s.press(SDL_SCANCODE_DOWN); s.press(SDL_SCANCODE_SPACE);
    check(!s.items.modal() && s.player.inventory().cards()[0]==0x1001,"Code reader consumed card or failed to exit");
    s.level.sectors[0].walls[0].type=0x3205;
    for (auto zone : s.level.codeTargets) {
        s.level.zoneIndex=zone;
        s.items.load(s.level); s.press(SDL_SCANCODE_E);
        check(s.items.modal() && s.items.interfaceState()->screen==interaction::Screen::Code,
              "Reading a zone code granted its keypad authorization");
        s.press(SDL_SCANCODE_BACKSPACE);
    }
    Session wrong(0x3508,1); card=0x4002; wrong.player.inventory().takeSupply(card);
    wrong.press(SDL_SCANCODE_E); wrong.press(SDL_SCANCODE_SPACE);
    check(wrong.items.interfaceState()->screen==interaction::Screen::Reader &&
          wrong.items.interfaceState()->notice=="CARD REFUSED...","Code terminal accepted wrong C identifier");
}
void sequenceTiming()
{
    using interaction::Phase;
    const auto enter = [](Session& s) {
        s.press(SDL_SCANCODE_E);
        s.enterLetters("IJEKAH", SDL_SCANCODE_SPACE);
        s.tap(SDL_SCANCODE_SPACE);
        check(s.items.modal() && s.items.interfaceState()->phase==Phase::CodeResult && s.items.interfaceState()->notice=="OK...",
              "Accepted code feedback skipped");
    };
    Session canceled(0x3606,0); enter(canceled); canceled.tap(SDL_SCANCODE_ESCAPE);
    check(!canceled.items.modal() && !canceled.items.planTransferred(),"Canceled code feedback granted plan");
    for(int rate:{30,60,120,160}) {
        Session s(0x3606,0); enter(s);
        for(unsigned i=0;i<300 && s.items.modal() && s.items.interfaceState()->phase!=Phase::Shutters;++i) s.tick();
        check(s.items.modal() && s.items.interfaceState()->phase==Phase::Shutters,"Plan never opened shutters");
        check(s.items.interfaceState()->transfer==100 && !s.items.planTransferred(),"Animation granted plan early");
        double time=0;
        while(time+1.0/rate<900.0/160-1e-8) {
            s.items.update(&s.camera,true,s.obstacles,s.player,s.audio,&s.control,1.0/rate); time+=1.0/rate;
            check(!s.items.planTransferred(),"Transfer completed before 900 DOS ticks");
        }
        s.items.update(&s.camera,true,s.obstacles,s.player,s.audio,&s.control,900.0/160-time);
        check(s.items.planTransferred() && s.items.modal() && s.items.interfaceState()->transfer==0,
              "Zero-count transfer did not grant exactly once before closing");
        for(unsigned i=0;i<30 && s.items.modal();++i) s.tick();
        check(!s.items.modal() && s.player.hudState().injectors==0,"Transfer failed to close or invented pickup");
    }
    Session opening(0x3606,0);opening.tap(SDL_SCANCODE_E);
    opening.tap(SDL_SCANCODE_SPACE);
    check(opening.items.interfaceState()->entered.empty(),"Opening confirmation leaked into keyboard");
    const auto frame=opening.items.interfaceState()->frame;
    opening.items.update(&opening.camera,false,opening.obstacles,opening.player,opening.audio,&opening.control,100);
    opening.items.update(&opening.camera,true,opening.obstacles,opening.player,opening.audio,&opening.control,100);
    check(opening.items.interfaceState()->frame==frame,"Unfocused animation caught up on resume");
    Session reader(0x3308,0x0107);std::uint16_t card=0x4001;reader.player.inventory().takeSupply(card);
    reader.press(SDL_SCANCODE_E);reader.tap(SDL_SCANCODE_SPACE);
    check(reader.level.connectionStates[7]==0x400,"Card granted access before insertion");
    for(unsigned i=0;i<200 && reader.items.modal() && reader.items.interfaceState()->phase!=Phase::CardResult;++i) reader.tick();
    check(reader.items.modal() && reader.items.interfaceState()->phase == Phase::CardResult,
          "Card never reached the result phase");
    check(reader.level.connectionStates[7]==0 && reader.player.inventory().cards()[0]==0x1001,
          "Inserted card did not unlock once or was consumed");
    for(unsigned i=0;i<250 && reader.items.modal();++i) reader.tick();
    check(!reader.items.modal(),"Reader result failed to withdraw and close automatically");
}
void localizedInventory(const interaction::Renderer& renderer)
{
    auto language = localization::Language::English;
    const localization::ScopedLanguage languageScope(language);
    interaction::State state;
    state.screen = interaction::Screen::Inventory;
    state.batteryCharge = 7200;
    const auto [english, spanish, french] = extremis_test::drawTranslations(
        renderer, state, language, "inventory rendering failed", "Localized inventory did not change pixels");
    for (int y = 11; y < 36; ++y) {
        const auto border = 180 + y * 320;
        check(english[border]==spanish[border] && english[border]==french[border],
              "Inventory section border changed with language");
    }
    state.selection = 1;
    const auto bottleRow = [&](int reserve, bool prompt = false) {
        state.oxygenReserve = reserve;
        state.inventoryUse = prompt;
        std::vector<std::uint32_t> pixels(320 * 200);
        check(renderer.draw(pixels, state), "Oxygen inventory failed to render");
        // The nine-pixel inventory font can put accents above either row.
        return std::vector<std::uint32_t>(pixels.begin() + 145 * 320, pixels.begin() + 155 * 320);
    };
    using localization::Language;
    for (auto locale : {Language::English, Language::Spanish, Language::French}) {
        extremis_test::selectLanguage(language, locale);
        const auto quarter = bottleRow(72000);
        check(quarter == bottleRow(72000, true) && quarter == bottleRow(72001) &&
              quarter != bottleRow(71999) && quarter != bottleRow(288000),
              "Reserve percentage failed to follow the bottle or confirmation");
        check(bottleRow(-1) != bottleRow(0) && bottleRow(0) != bottleRow(1),
              "Missing, empty and sub-percent bottles were conflated");
    }
}

void localizedInjectors(const interaction::Renderer& renderer)
{
    using localization::Language;
    for (auto language : {Language::English, Language::Spanish, Language::French}) {
        const localization::ScopedLanguage languageScope(language);
        interaction::State state;
        state.screen = interaction::Screen::Inventory;
        state.selection = 2;
        const auto draw = [&](int first, int second) {
            std::vector<std::uint32_t> pixels(320 * 200);
            state.injectors = {first, second};
            check(renderer.draw(pixels, state), "Injector inventory draw failed");
            return pixels;
        };
        std::vector<std::vector<std::uint32_t>> pages;
        for (int first : {-1, 0, 100}) {
            for (int second : {-1, 0, 100}) {
                auto page = draw(first, second);
                check(std::find(pages.begin(), pages.end(), page) == pages.end(),
                      "Different injector slots rendered as the same inventory");
                pages.push_back(std::move(page));
            }
        }
        state.inventoryUse = true;
        check(draw(100, 0) != draw(0, 100), "Confirmation hid the remaining injector's slot");
        for (bool visible : {true, false}) {
            state.blinkVisible = visible;
            state.useSelection = 0;
            const auto first = draw(100, 100);
            state.useSelection = 1;
            check(first != draw(100, 100), "Active injector selection is invisible");
        }
    }
}

void localizedOffers(const interaction::Renderer& renderer)
{
    using localization::Language;
    for (auto language : {Language::English, Language::Spanish, Language::French}) {
        const localization::ScopedLanguage languageScope(language);
        interaction::State state;
        const auto draw = [&] {
            std::vector<std::uint32_t> pixels(320 * 200);
            check(renderer.draw(pixels, state), "Locker offer draw failed");
            for (int y = 0; y < 200; ++y) {
                for (int x = 0; x < 320; ++x) {
                    if (y < 25 || y >= 125 || x < 62 || x >= 258)
                        check(!pixels[y * 320 + x], "Locker offer escaped the original panel");
                }
            }
            return pixels;
        };
        state.screen = interaction::Screen::Supply;
        state.replacing = true;
        state.contents = 0x1708;
        state.offers = {{0x1708, 0x11c2, 0, 0, 0, player::Transfer::Exchanged}};
        const auto quarter = draw();
        state.offers.front().outgoing = 0x1384;
        check(draw() != quarter, "Oxygen exchange hid the previous bottle's charge");
        state.offers.front().outgoing = 0x1000;
        const auto empty = draw();
        state.offers.front().outgoingRemainder = 1;
        check(draw() != empty, "One remaining tick looked like an empty bottle");
        for (std::uint16_t amount : {0x11c2, 0x01c2}) {
            state.contents = amount;
            auto& offer = state.offers.front();
            offer = {amount, amount, 0, 0, 0, player::Transfer::Exchanged};
            const auto equal = draw();
            offer.incomingRemainder = 1;
            const auto gain = draw();
            offer.incomingRemainder = 0;
            offer.outgoingRemainder = 1;
            const auto loss = draw();
            check(gain != equal && loss != equal && gain != loss,
                  "Matching percentages hid a gain or loss of one tick");
        }
        state.replacing = false;
        state.contents = player::emptyPanel;
        state.offers = {{player::emptyPanel, 0x2000, 0, 0, 0, player::Transfer::Deposited},
                        {player::emptyPanel, 0x2064, 0, 0, 1, player::Transfer::Deposited}};
        const auto first = draw();
        state.offerIndex = 1;
        check(draw() != first, "Deposit did not show the selected injector");
        for (bool visible : {true, false}) {
            state.blinkVisible = visible;
            state.selection = 0;
            const auto yes = draw();
            state.selection = 1;
            check(draw() != yes, "Deposit choice was invisible");
        }
        state.screen = interaction::Screen::Weapon;
        state.offerIndex = 0;
        state.contents = 0x1000;
        state.offers = {{0x1000, 0x3001, 0, 0, 3, player::Transfer::Exchanged, true}};
        const auto armed = draw();
        state.offers.front().outgoing = 0x3000;
        check(draw() != armed, "Weapon exchange hid the rounds being returned");
    }
}

void replacementCardTitles(const interaction::Resources& resources)
{
    bool simplified = false;
    interaction::Renderer renderer(resources);
    renderer.setSimplifiedNamesPreference(&simplified);
    interaction::State state;
    state.screen = interaction::Screen::Cards;
    state.cards = {1, 0x1002, 0x2003};
    state.replacing = true;
    const auto title = [&](bool enabled) {
        simplified = enabled;
        std::vector<std::uint32_t> pixels(320 * 200);
        check(renderer.draw(pixels, state), "Card replacement draw failed");
        return std::vector<std::uint32_t>(pixels.begin() + 11 * 320, pixels.begin() + 35 * 320);
    };
    using localization::Language;
    for (auto language : {Language::English, Language::Spanish, Language::French}) {
        const localization::ScopedLanguage languageScope(language);
        for (std::uint16_t base : {0x3000, 0x4000, 0x5000}) {
            const int count = base == 0x3000 ? 9 : base == 0x4000 ? 14 : 5;
            for (int id = 1; id <= count; ++id) {
                state.contents = std::uint16_t(base + id);
                check(title(false) != title(true), "Incoming card ignored simplified names during replacement");
            }
        }
    }
}

void bombGraphics(const interaction::Resources& resources, const interaction::Renderer& renderer)
{
    using localization::Language;
    const auto palette = vortex::palette::pack(resources.palette);
    interaction::State state;
    state.screen = interaction::Screen::Inventory;
    state.selection = 4;
    std::vector<std::uint32_t> pixels(320 * 200);
    for (auto language : {Language::English, Language::Spanish, Language::French}) {
        const localization::ScopedLanguage languageScope(language);
        for (int mine : {-1, 100}) {
            state.mine = mine;
            const auto& sprite = resources.inventory[mine < 0 ? 15 : 22];
            check(sprite.width == 34 && sprite.height == 60 && !sprite.anchorX && !sprite.anchorY,
                  "Unexpected DAM10 inventory sprite");
            for (int choice : {-1, 0, 1}) {
                if (mine < 0 && choice >= 0) continue;
                state.inventoryUse = choice >= 0;
                state.useSelection = choice < 0 ? 0 : unsigned(choice);
                check(renderer.draw(pixels, state), "Cannot draw the DAM10 page");
                for (int y = 0; y < 60; ++y)
                    for (int x = 0; x < 34; ++x)
                        check(pixels[(60 + y) * 320 + 198 + x] == palette[sprite.indices[y * 34 + x]],
                              "DAM10 page or prompt differs from INVENT_A");
            }
        }
    }
}

void originals(const std::filesystem::path& directory)
{
    const auto resources=interaction::load(directory);
    for(std::string_view character:{"á","é","í","ó","ú","Á","É","Í","Ó","Ú",
                                    "ñ","Ñ","ü","Ü","ç","Ç","à","è","ê","â","ô","û","¿","¡"}) {
        std::vector<std::uint32_t> pixels(64000,0);
        interface_font::draw(pixels,resources.tinyFont,0xffffffff,character,30,30);
        check(std::count(pixels.begin()+30*320+30,pixels.begin()+36*320,0xffffffff)>0,
              (std::string("Real TYPO_3X5 glyph disappeared: ")+std::string(character)).c_str());
        const auto g=localization::glyph(character,0);
        if(g.mark!='i' && g.mark!='c')
            check(std::count(pixels.begin()+28*320+30,pixels.begin()+30*320+34,0xffffffff)>0,
                  (std::string("Real TYPO_3X5 accent disappeared: ")+std::string(character)).c_str());
    }
    const interaction::Renderer renderer(resources);
    localizedInventory(renderer);
    localizedOffers(renderer);
    localizedInjectors(renderer);
    bombGraphics(resources, renderer);
    replacementCardTitles(resources);
    std::filesystem::create_directories("build/panel-debug");
    const auto savePixels = [](std::vector<std::uint32_t>& pixels, const std::string& name) {
        const auto path = "build/panel-debug/" + name + ".bmp";
        extremis_test::saveDosFrame(pixels, path.c_str());
    };
    const auto save = [&](const interaction::State& state, const std::string& name) {
        std::vector<std::uint32_t> pixels(320 * 200, 0x121212ff);
        check(renderer.draw(pixels, state), "Original modal composition failed");
        savePixels(pixels, name);
    };

    unsigned screenIndex = 0;
    for (const auto screen : allScreens) {
        interaction::State state; state.screen=screen; state.contents=screen==interaction::Screen::Weapon?0x11f4:0x3001;
        state.cards={1,0x1001,-1};
        if(screen==interaction::Screen::Reader) state.notice="VALID CARD..... DOOR UNLOCKING!";
        if(screen==interaction::Screen::Codes) state.notice="CODE ZONE C200  IJEKAH";
        save(state, "interface-" + std::to_string(screenIndex++));
    }
    // Real overlays are darkening masks, not illuminated labels.
    for(const auto* bank:{&resources.supplies,&resources.weapons})
        for(unsigned index:{14u,15u})
            check(std::all_of((*bank)[index].indices.begin(),(*bank)[index].indices.end(),
                             [](auto c){return c==0 || c==220;}),"Original option overlay palette changed");
    for(auto screen:{interaction::Screen::Inventory,interaction::Screen::Cards,
                    interaction::Screen::Supply,interaction::Screen::Weapon}) {
        auto language = localization::Language::English;
        const localization::ScopedLanguage languageScope(language);
        interaction::State state; state.screen=screen;
        state.contents=screen==interaction::Screen::Weapon?0x11f4:0x0064;
        state.batteryCharge=72000;
        state.cards={1,0x1001,-1};
        const auto name=screen==interaction::Screen::Inventory?"inventory":screen==interaction::Screen::Cards?"cards":
                        screen==interaction::Screen::Supply?"supply":"weapon";
        std::array<std::vector<std::uint32_t>,3> rendered;
        for(unsigned i=0;i<3;++i) {
            extremis_test::selectLanguage(language, static_cast<localization::Language>(i));
            rendered[i].assign(64000,0x121212ff);
            check(renderer.draw(rendered[i],state),"Localized modal draw failed");
            savePixels(rendered[i], std::string(name) + "-language-" + std::to_string(i));
        }
        check(rendered[0]!=rendered[1] && rendered[0]!=rendered[2] && rendered[1]!=rendered[2],
              (std::string("Real-resource modal did not distinguish EN/ES/FR: ")+name).c_str());
        extremis_test::selectLanguage(language, localization::Language::English);
        std::vector<std::uint32_t> restored(64000,0x121212ff);
        check(renderer.draw(restored,state) && restored==rendered[1],"Language change required reopening modal");
    }
    for(unsigned variant=0;variant<3;++variant) {
        interaction::State state;
        state.screen=variant==2?interaction::Screen::Inventory:interaction::Screen::Supply;
        state.contents=variant==0?0x3001:0x0064;
        state.replacing=variant==1;
        state.inventoryUse=variant==2;
        state.batteryCharge=72000;
        auto language = localization::Language::English;
        const localization::ScopedLanguage languageScope(language);
        extremis_test::drawTranslations(renderer, state, language, "variant draw failed",
                                        "Card, battery or inventory-use modal was not localized");
        const auto prefix = "variant-" + std::to_string(variant);
        save(state, prefix + "-fr");
        extremis_test::selectLanguage(language, localization::Language::Spanish);
        save(state, prefix + "-es");
    }
    for(unsigned selection=0;selection<2;++selection) {
        interaction::State state; state.screen=interaction::Screen::Supply; state.contents=0x4001;
        state.selection=selection; save(state,selection?"pickup-no":"pickup-yes");
    }
    for(unsigned phase=0;phase<4;++phase) {
        interaction::State state; state.selection=0; state.pressedKey=0; state.fingerPhase=phase;
        save(state,"finger-"+std::to_string(phase));
    }
    for(auto screen:{interaction::Screen::Plan,interaction::Screen::Supply,interaction::Screen::Weapon}) {
        for(auto phase:{interaction::Phase::PanelSlide,interaction::Phase::PanelZoom,interaction::Phase::Shutters,
                        interaction::Phase::ContentMove,interaction::Phase::ContentReveal}) {
            if(screen==interaction::Screen::Plan && (phase==interaction::Phase::ContentMove || phase==interaction::Phase::ContentReveal)) continue;
            interaction::State state;state.screen=screen;state.phase=phase;state.frame=10;
            state.contents=screen==interaction::Screen::Weapon?0x11f4:0x4001;
            save(state,"sequence-"+std::to_string(int(screen))+"-"+std::to_string(int(phase)));
        }
    }
    {
        interaction::State plan;plan.screen=interaction::Screen::Plan;
        std::vector<std::uint32_t> pixels(64000,0);renderer.draw(pixels,plan);
        const auto c=resources.palette[102];const auto ink=(std::uint32_t(c.r)<<24)|(std::uint32_t(c.g)<<16)|(std::uint32_t(c.b)<<8)|255;
        check(std::count(pixels.begin()+51*320+142,pixels.begin()+59*320,ink)>0,"Original TRANSFER text is invisible");
    }
    for(unsigned frame=0;frame<5;++frame) {
        interaction::State movie;movie.phase=interaction::Phase::Movie;movie.movieSeconds=frame*33.0/160;
        save(movie,"weapon-movie-"+std::to_string(frame));
    }
    interaction::State rejected; rejected.screen=interaction::Screen::Cards;
    rejected.cards={1,0x1001,0x2001}; rejected.notice="Incompatible card type";
    save(rejected,"cards-rejected");
    for(unsigned section=0;section<6;++section) {
        auto language = localization::Language::English;
        const localization::ScopedLanguage languageScope(language);
        interaction::State state; state.screen=interaction::Screen::Inventory;
        state.selection=section; state.cards={1,0x1001,-1}; state.injectors={100,0}; state.oxygenReserve=144000;
        for(unsigned i=0;i<3;++i) {
            extremis_test::selectLanguage(language, static_cast<localization::Language>(i));
            save(state,"inventory-section-"+std::to_string(section)+"-language-"+std::to_string(i));
        }
    }
    interaction::State lift; lift.screen=interaction::Screen::Elevator; lift.elevatorIndex=1;
    for(unsigned row=0;row<4;++row) { lift.selection=row; save(lift,"elevator-"+std::to_string(row)); }
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");
    Session audible; audible.audio.load(directory); audible.press(SDL_SCANCODE_I);
    const auto motor=audible.audio.effectStatistics(11);
    check(motor && motor->requests==1,"Inventory opening did not request original BANK[11]");
    for(int frame=0;frame<100;++frame) audible.tick();
    check(audible.audio.effectStatistics(11).value().requests==1,"Visible modal retriggered interface motor");
    audible.press(SDL_SCANCODE_ESCAPE);
    check(audible.audio.effectStatistics(11).value().requests==2,"Inventory close motor missing or duplicated");
    std::cout<<"Original modal banks, PAL_DI, fonts and nine compositions verified.\n";
}
}
int main(int argc,char* argv[])
{
    try {
        if ((argc==3 || argc==4) && std::string_view(argv[1])=="--locker") {
            lockerInteraction(argv[2],argc==4?argv[3]:"");
            return 0;
        }
        graphics();
        checksum();
        keypadExit();
        zoneAuthorizations();
        lockerCodePreference();
        flows();
        selectionRegressions();
        detectorInventory();
        batteryCabinet();
        bombInventory();
        inventoryAndElevator();
        originalTravel();
        unifiedControls();
        cardCountsAndLiftDirections();
        capacityAndPlan();
        pauseAndFailures();
        codeTerminal();
        sequenceTiming();
        missingVariants();
        destructionReaders();
        if (argc == 2) originals(argv[1]);
        if (argc == 3 && std::string_view(argv[1]) == "--lab") {
            originalTravelLab(argv[2]);
            allPanelsLab(argv[2]);
            campaignCards(argv[2]);
        }
        std::cout<<"Original interaction coordinates, bounds, resources and code format passed.\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
