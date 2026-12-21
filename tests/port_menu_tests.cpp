#include "extremis/render/first_person/presentation/first_person_view.h"
#include "app/startup/port_menu.h"
#include "app/startup/port_menu_state.h"
#include "../src/app/startup/port_menu_layout.h"
#include "../src/app/startup/port_menu_view.h"
#include "extremis/ui/original_font.h"
#include "extremis/ui/utf8_glyph.h"
#include "extremis/ui/localization.h"
#include "platform/sdl/video/backend_renderer.h"
#include "test_sdl.h"

#include <SDL3/SDL.h>
#include <vortex/platform/sdl_presentation.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {
using app::menu_detail::renderPortMenu;
using app::menu_detail::rowHeight;
using app::menu_detail::rowTop;
using app::menu_detail::submenuLeft;
using app::menu_detail::submenuRight;
using extremis_test::Renderer;
using extremis_test::Window;

void choose(PortMenuState& menu, unsigned index)
{
    const auto rows = menu.rowCount();
    assert(index < rows);
    for (unsigned step = 0; step < rows && menu.selection() != index; ++step)
        menu.key(SDL_SCANCODE_DOWN);
    assert(menu.selection() == index);
    assert(menu.key(SDL_SCANCODE_RETURN) == PortMenuChoice::None);
}

void openVideo(PortMenuState& menu, bool paused)
{
    choose(menu, paused ? 3 : 2);
    choose(menu, 0);
    assert(menu.page() == PortMenuPage::Video);
}

void queueKey(SDL_Window* window, SDL_Scancode key)
{
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = SDL_GetWindowID(window);
    event.key.scancode = key;
    assert(SDL_PushEvent(&event));
}

bool hasInk(SDL_Surface* surface, int x, int y)
{
    Uint8 red, green, blue, alpha;
    assert(SDL_ReadSurfacePixel(surface, x, y, &red, &green, &blue, &alpha));
    return red >= 100;
}

unsigned checkLabelInk(SDL_Surface* surface, float top)
{
    int first = surface->w;
    int last = -1;
    unsigned topStrokeCount = 0;
    for (int y = int(top) - 5; y < int(top + rowHeight) + 5; ++y) {
        unsigned strokes = 0;
        bool previousInk = false;
        for (int x = 0; x < surface->w; ++x) {
            const bool ink = hasInk(surface, x, y);
            if (ink && !previousInk) ++strokes;
            previousInk = ink;
            if (!ink) continue;
            assert(y >= top && y < top + rowHeight);
            first = std::min(first, x);
            last = std::max(last, x);
        }
        if (!topStrokeCount) topStrokeCount = strokes;
    }
    assert(first > submenuLeft + 13 && last < submenuRight - 3 && last - first > 150);
    assert(std::abs(first + last - surface->w) < 10);
    return topStrokeCount;
}

void checkGraphicsNotice(SDL_Surface* surface)
{
    constexpr int lineHeight = 13;
    for (int line = 0; line < 2; ++line) {
        const int top = 339 + lineHeight * line;
        unsigned ink = 0;
        for (int y = top; y < top + lineHeight; ++y) {
            for (int x = 0; x < surface->w; ++x) {
                if (!hasInk(surface, x, y)) continue;
                assert(x > submenuLeft && x < submenuRight);
                ++ink;
            }
        }
        assert(ink > 0);
    }
}

void gameplayTranslations(SDL_Renderer* renderer, SDL_Surface* surface, const original_font::Font* font)
{
    struct Labels {
        UserLanguage language;
        const char* page;
        const char* option;
        const char* multi;
        const char* map;
        const char* names;
        const char* on;
        const char* off;
        const char* back;
    };
    for (const auto& text : std::array<Labels,3>{{
        {UserLanguage::English,"GAMEPLAY","IGNORE LOCKER CODES","ENABLE MULTIPLE WEAPON SLOTS","ENHANCED MAP","SIMPLIFIED NAMES","ON","OFF","BACK"},
        {UserLanguage::Spanish,"JUGABILIDAD","IGNORAR CÓDIGOS DE TAQUILLAS","HABILITAR VARIAS RANURAS DE ARMAS","MAPA MEJORADO","NOMENCLATURA SIMPLIFICADA","ACTIVADO","DESACTIVADO","VOLVER"},
        {UserLanguage::French,"JOUABILITÉ","IGNORER LES CODES DES CASIERS","ACTIVER PLUSIEURS EMPLACEMENTS D'ARMES","CARTE AMÉLIORÉE","NOMENCLATURE SIMPLIFIÉE","ACTIVÉ","DÉSACTIVÉ","RETOUR"}
    }}) {
        for (bool paused : {false,true}) {
            UserSettings settings;
            settings.language=text.language;
            PortMenuState menu(paused,settings);
            choose(menu,paused?3:2);
            assert(menu.label(4)==text.page);
            choose(menu,4);
            assert(menu.page()==PortMenuPage::Gameplay && menu.pageTitle()==std::string_view(text.page));
            assert(menu.rowCount()==5 && menu.label(4)==text.back);
            const auto top=rowTop(0,menu.rowCount(),true);
            for (bool enabled : {false,true}) {
                assert(settings.ignoreLockerCodes==enabled);
                assert(menu.label(0)==std::string(text.option)+" : "+(enabled?text.on:text.off));
                menu.key(SDL_SCANCODE_DOWN); // Leave the option free of the selection effect.
                assert(renderPortMenu(renderer,font,menu,0.,1.,0,0));
                const auto topStrokeCount = checkLabelInk(surface, top);
                // Acute marks sit above the capital letters on the first lit scanline.
                if (text.language==UserLanguage::Spanish) assert(topStrokeCount==1); // CÓDIGOS
                if (text.language==UserLanguage::French) assert(topStrokeCount==(enabled?1u:2u)); // ACTIVÉ / DÉSACTIVÉ
                menu.pointerClick(320,top+rowHeight/2);
            }
            assert(!settings.ignoreLockerCodes);
            menu.key(SDL_SCANCODE_DOWN); // Focus the new option without toggling it.
            assert(menu.selection()==1 && menu.label(1)==std::string(text.multi)+" : "+text.off);
            menu.key(SDL_SCANCODE_RIGHT);
            assert(settings.enableMultipleWeaponSlots && menu.label(1)==std::string(text.multi)+" : "+text.on);
            menu.key(SDL_SCANCODE_LEFT);
            assert(!settings.enableMultipleWeaponSlots && menu.label(1)==std::string(text.multi)+" : "+text.off);
            menu.key(SDL_SCANCODE_DOWN);
            assert(menu.selection()==2 && menu.label(2)==std::string(text.map)+" : "+text.off);
            menu.key(SDL_SCANCODE_RIGHT);
            assert(settings.enhancedMap && menu.label(2)==std::string(text.map)+" : "+text.on);
            menu.key(SDL_SCANCODE_LEFT);
            assert(!settings.enhancedMap && menu.label(2)==std::string(text.map)+" : "+text.off);
            menu.key(SDL_SCANCODE_DOWN);
            assert(menu.selection()==3 && menu.label(3)==std::string(text.names)+" : "+text.off);
            menu.key(SDL_SCANCODE_RETURN);
            assert(settings.simplifiedNames && menu.label(3)==std::string(text.names)+" : "+text.on);
            menu.key(SDL_SCANCODE_LEFT);
            assert(!settings.simplifiedNames && menu.label(3)==std::string(text.names)+" : "+text.off);
            choose(menu,4);
            assert(menu.page()==PortMenuPage::Options);
            choose(menu,5);
            assert(menu.page()==PortMenuPage::Graphics);
            assert(menu.rowCount()==5 && menu.label(4)==text.back);
            choose(menu,3);
            assert(settings.render.preferences.enhancedGore);
            menu.key(SDL_SCANCODE_LEFT);
            assert(!settings.render.preferences.enhancedGore);
            assert(renderPortMenu(renderer,font,menu,0.,1.,0,0));
            checkGraphicsNotice(surface);
            menu.key(SDL_SCANCODE_ESCAPE);
            assert(menu.page()==PortMenuPage::Options);
            menu.key(SDL_SCANCODE_ESCAPE);
            assert(menu.page()==PortMenuPage::Main);
        }
    }
}

void queueClick(SDL_Window* window, float y)
{
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.windowID = SDL_GetWindowID(window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 320;
    event.button.y = y;
    assert(SDL_PushEvent(&event));
}

void checkDefaultOptions(const UserSettings& settings)
{
    assert(!settings.ignoreLockerCodes && !settings.enableMultipleWeaponSlots && !settings.enhancedMap && !settings.simplifiedNames);
    assert(!settings.classicControls && !settings.vsync && settings.language == UserLanguage::English);
    const auto& prefs = settings.render.preferences;
    assert(prefs.aspectChoice == 3 && prefs.fovDegrees == 70 && !prefs.fisheyeEnabled);
    assert(prefs.floorAndCeiling && prefs.lighting == LightingMode::Original);
    assert(settings.render.mode.renderScale == 1 && !settings.render.mode.nativeMax);
}

UserSettings invalidOptions(const std::filesystem::path& path, const UserSettings& defaults)
{
    {
        std::ofstream file(path);
        file << "garbage\naspect=-1\nresolution=99999\nfov=130\nfov=69\nfov=90suffix\n"
                "fisheye=not-a-number\nfloor_and_ceiling=2\n"
                "colored_lights=-9\nvsync=0x1\nmaster_volume=500\nclassic_controls=9\nlanguage=3\n"
                "enable_multiple_weapon_slots=9\nenable_multiple_weapon_slots=-1\n"
                "enhanced_map=2\nenhanced_map=-1\nsimplified_names=2\nsimplified_names=-1\n"
                "master_volume=50\n";
    }
    auto settings = loadUserSettings(path);
    checkDefaultOptions(settings);
    for (unsigned legacy : {0u, 1u}) {
        std::ofstream(path) << "lighting=3\ncolored_lights=" << legacy << '\n';
        const auto migrated = loadUserSettings(path);
        assert(unsigned(migrated.render.preferences.lighting) == legacy);
        assert(saveUserSettings(path, migrated));
        assert(unsigned(loadUserSettings(path).render.preferences.lighting) == legacy);
    }
    for (const auto* keys : {"lighting=2\ncolored_lights=0\n", "colored_lights=1\nlighting=2\n"}) {
        std::ofstream(path) << keys;
        assert(loadUserSettings(path).render.preferences.lighting == LightingMode::Vortex);
    }
    assert(settings.masterVolume == 50 && settings.audioGain() == .5f);
    std::ofstream(path) << "master_volume=-1\naspect=4xyz\nfisheye=1suffix\n";
    assert(loadUserSettings(path).masterVolume == defaults.masterVolume);
    return settings;
}

void queueOptionChanges(SDL_Window* window)
{
    // Use the same blocking menu that the application opens from gameplay.
    SDL_FlushEvents(SDL_EVENT_FIRST,SDL_EVENT_LAST);
    queueClick(window,273); // OPTIONS from pause
    queueClick(window,110); // VIDEO
    queueClick(window,110); // aspect (Video has six rows)
    queueClick(window,156); // resolution
    queueClick(window,202); // backend
    queueClick(window,248); // VSync
    queueClick(window,294); // FOV
    queueKey(window,SDL_SCANCODE_ESCAPE);
    queueClick(window,294); // Graphics
    for(int y:{133,179,225,271}) queueClick(window,float(y));
    queueKey(window,SDL_SCANCODE_ESCAPE);
    queueClick(window,156); // AUDIO
    for (int i=0; i<5; ++i) queueKey(window,SDL_SCANCODE_LEFT);
    queueKey(window,SDL_SCANCODE_ESCAPE);
    queueClick(window,180); // CONTROLS
    queueKey(window,SDL_SCANCODE_RETURN);
    queueKey(window,SDL_SCANCODE_ESCAPE);
    queueClick(window,255); // GAMEPLAY
    queueKey(window,SDL_SCANCODE_RIGHT); // Locker bypass
    for (unsigned row = 1; row < 4; ++row)
        queueClick(window, rowTop(row, 5, true) + rowHeight / 2);
    for (int i=0; i<3; ++i) queueKey(window,SDL_SCANCODE_ESCAPE);
}

void editPausedOptions(vortex::presentation::Display::Handles handles, UserSettings& settings,
                       const std::filesystem::path& path)
{
    auto [window, renderer] = handles;
    settings.render.mode.renderScale = maxDosResolutionScale;
    initializePortVideo(window, renderer, settings);
    assert(settings.render.mode.renderScale == 1 && !settings.render.mode.nativeMax);
    assert(settings.render.mode.requestedSize.height == 200);

    queueOptionChanges(window);
    std::vector<float> liveGains;
    assert(showPortMenu(window,renderer,{},true,settings,path,
        [&](float gain) { liveGains.push_back(gain); }).choice == PortMenuChoice::Resume);
    assert(settings.ignoreLockerCodes && settings.enableMultipleWeaponSlots && settings.enhancedMap && settings.simplifiedNames);
    assert(liveGains.size()==5 && liveGains.front()==.4f && liveGains.back()==0.f);
}

void checkSavedOptions(const UserSettings& settings, const UserSettings& defaults)
{
    assert(settings.render.preferences.enhancedGore);
    assert(settings.render.preferences.fovDegrees == 75);
    assert(!settings.render.preferences.effectiveGore("0"));
    assert(settings.render.preferences.effectiveGore(nullptr));
    assert(!defaults.render.preferences.effectiveGore(nullptr));
    assert(defaults.render.preferences.effectiveGore("1"));
    assert(settings.backend==platform::sdl::RenderBackend::CPU);
    assert(settings.ignoreLockerCodes && settings.enableMultipleWeaponSlots && settings.enhancedMap && settings.simplifiedNames);
    assert(settings.render.preferences.aspectChoice == 0 && settings.render.preferences.fisheyeEnabled &&
           !settings.render.preferences.floorAndCeiling && settings.render.preferences.lighting == LightingMode::Vortex);
    assert(settings.render.mode.renderScale == 2 && !settings.render.mode.nativeMax);
    assert(settings.masterVolume == 0 && settings.audioGain() == 0.f && settings.classicControls &&
           settings.vsync && settings.language == UserLanguage::English);
}

void reopenMenu(vortex::presentation::Display::Handles handles, UserSettings& settings,
                const std::filesystem::path& path)
{
    auto [window, renderer] = handles;
    initializePortVideo(window,renderer,settings);
    int interval = 0;
    assert(SDL_GetRenderVSync(renderer,&interval) && interval == 1);
    assert(settings.render.mode.requestedSize.width == 640 && settings.render.mode.requestedSize.height == 400);

    // Change CPU to Automatic on the dummy video driver. GPU initialization
    // falls back to software and the current menu keeps processing its input.
    for (auto key : {SDL_SCANCODE_DOWN,SDL_SCANCODE_DOWN,SDL_SCANCODE_RETURN,
                     SDL_SCANCODE_RETURN,SDL_SCANCODE_DOWN,SDL_SCANCODE_DOWN,
                     SDL_SCANCODE_LEFT,SDL_SCANCODE_ESCAPE,SDL_SCANCODE_ESCAPE})
        queueKey(window,key);
    queueClick(window,176);
    unsigned releases=0;
    const auto restart = showPortMenu(window, renderer, {}, false, settings, path, {}, [&] { ++releases; });
    assert(restart.choice == PortMenuChoice::NewGame);
    assert(releases==1 && renderer==SDL_GetRenderer(window));
    assert(std::string_view(SDL_GetRendererName(renderer))=="software");
    assert(loadUserSettings(path).backend==platform::sdl::RenderBackend::Automatic);
    assert(SDL_GetRenderVSync(renderer,&interval) && interval==1);

    // Main menu still accepts the keyboard and pointer in Classic.
    queueClick(window,176);
    assert(showPortMenu(window,renderer,{},false,settings,path).choice == PortMenuChoice::NewGame);
    queueKey(window,SDL_SCANCODE_DOWN);
    queueKey(window,SDL_SCANCODE_RETURN);
    SDL_Event text{};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = SDL_GetWindowID(window);
    text.text.text = "ATILAHUN";
    assert(SDL_PushEvent(&text));
    queueKey(window,SDL_SCANCODE_RETURN);
    const auto continuation = showPortMenu(window,renderer,{},false,settings,path);
    assert(continuation.choice == PortMenuChoice::Continue && continuation.checkpoint);
    assert(settings.classicControls && settings.render.mode.renderScale == 2 && settings.masterVolume == 0);
    assert(SDL_GetRenderVSync(renderer,&interval) && interval == 1);

    queueClick(window,273); // OPTIONS from pause
    queueClick(window,255); // GAMEPLAY
    queueKey(window,SDL_SCANCODE_RETURN);
    for (int i=0; i<3; ++i) queueKey(window,SDL_SCANCODE_ESCAPE);
    assert(showPortMenu(window,renderer,{},true,settings,path).choice==PortMenuChoice::Resume);
    assert(!settings.ignoreLockerCodes && !loadUserSettings(path).ignoreLockerCodes);
}

void volumeAndResolutionLimits(SDL_Window* window, SDL_Renderer* renderer, UserSettings& settings,
                               const std::filesystem::path& path)
{
    settings.render.mode.nativeMax = true;
    settings.render.preferences.aspectChoice = 2;
    settings.masterVolume = 100;
    assert(saveUserSettings(path,settings));
    auto max = loadUserSettings(path);
    assert(max.render.mode.nativeMax && max.masterVolume == 100 && max.audioGain() == 1.f);
    PortMenuState volumeState(false,max,renderer);
    choose(volumeState,2); // OPTIONS
    choose(volumeState,1); // AUDIO
    volumeState.key(SDL_SCANCODE_LEFT);
    assert(max.masterVolume==90);
    volumeState.key(SDL_SCANCODE_RIGHT);
    assert(max.masterVolume==100);
    volumeState.key(SDL_SCANCODE_RIGHT);
    assert(max.masterVolume==100);
    volumeState.key(SDL_SCANCODE_DOWN);
    volumeState.key(SDL_SCANCODE_UP);
    assert(volumeState.selection()==0);
    volumeState.pointerClick(320,178);
    assert(max.masterVolume==100);
    initializePortVideo(window,renderer,max);
    assert(max.render.mode.nativeWidth > 0 && max.render.mode.nativeHeight > 0);
    assert(max.render.mode.requestedSize.width <= max.render.mode.nativeWidth &&
           max.render.mode.requestedSize.height >= 200);
    for (auto language : {UserLanguage::Spanish,UserLanguage::French,UserLanguage::English}) {
        max.language = language;
        assert(saveUserSettings(path, max));
        assert(loadUserSettings(path).language==language);
    }
}

void persistence(const std::filesystem::path& directory)
{
    std::filesystem::create_directories(directory);
    const auto path = directory / "settings.ini";
    const auto cfg = directory / "EXTREMIS.CFG";
    const auto lab = directory / "GAME.LAB";
    constexpr auto labContents = "Read-only game data fixture";
    std::filesystem::remove(path);
    std::ofstream(cfg,std::ios::binary) << std::string(13,'\0');
    std::ofstream(lab,std::ios::binary) << labContents;
    const auto defaults = loadUserSettings(path);
    checkDefaultOptions(defaults);
    assert(defaults.backend == platform::sdl::RenderBackend::Automatic);
    assert(defaults.masterVolume == 80);
    assert(!loadUserSettings(path, cfg).render.preferences.floorAndCeiling);
    auto settings = invalidOptions(path, defaults);

    vortex::presentation::Display display;
    extremis_test::checkSdl(display.open({"Options regression", 640, 400}, extremis_test::softwareRenderer));
    editPausedOptions(display.handles(), settings, path);

    // Reopen on the same window, reloading preferences while no renderer is live.
    auto [window, renderer] = display.handles();
    vortex::presentation::RenderState previous(renderer);
    const auto status = vortex::presentation::replaceRenderer(window, renderer, previous, [] {},
        [&](SDL_Window* current) {
            settings = loadUserSettings(path, cfg);
            checkSavedOptions(settings, defaults);
            return extremis_test::softwareRenderer(current);
        }, [](SDL_Window*) {});
    previous.rebind(nullptr); // A cold start uses the new renderer's defaults.
    assert(status == vortex::presentation::RendererChange::ready && renderer);
    reopenMenu(display.handles(), settings, path);
    volumeAndResolutionLimits(window, renderer, settings, path);
    std::ifstream resources(lab,std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(resources),{}};
    assert(bytes == labContents && !loadUserSettings({},cfg).render.preferences.floorAndCeiling);
}

#ifdef EXTREMIS_VORTEX_GPU
void backendStartup()
{
    using platform::sdl::activeGpuApi;
    using platform::sdl::createBackendRenderer;
    using platform::sdl::RenderBackend;
    const extremis_test::SdlSession video(SDL_INIT_VIDEO);
    const Window window(SDL_CreateWindow("Backend startup test", 32, 32, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    assert(window);
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "EXTREMIS_RENDER_BACKEND");
    UserSettings saved;
    for (auto choice : {RenderBackend::Automatic, RenderBackend::GPU}) {
        std::string reason;
        const Renderer fallback(createBackendRenderer(window.get(), choice,
            [](SDL_Renderer*) { return SDL_SetError("Rejected test initialization"); }, &reason),
            SDL_DestroyRenderer);
        assert(fallback && !activeGpuApi(fallback.get()));
        assert(reason == (choice == RenderBackend::GPU ? "Rejected test initialization" : ""));
    }
    {
        const Renderer selected(createBackendRenderer(window.get(), saved.backend, validateFirstPersonGpu),
                                SDL_DestroyRenderer);
        assert(selected && activeGpuApi(selected.get()));
#ifdef __APPLE__
        assert(std::string_view(activeGpuApi(selected.get())) == "Metal");
#endif
    }
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "EXTREMIS_RENDER_BACKEND", "cpu", true);
    const Renderer forced(createBackendRenderer(window.get(), saved.backend, validateFirstPersonGpu),
                          SDL_DestroyRenderer);
    assert(forced && std::string_view(SDL_GetRendererName(forced.get())) == "software");
    assert(!activeGpuApi(forced.get()) && saved.backend == RenderBackend::Automatic);
}
#endif

void checkGlyphs(std::string_view value)
{
    for (std::size_t i = 0; i < value.size();) {
        const auto g = localization::glyph(value, i);
        assert(g.bytes > 0 && i + g.bytes <= value.size());
        assert(g.base != '?' || value[i] == '?' || g.mark == 'i');
        i += g.bytes;
    }
}

void translations()
{
    for (const auto& entry:localization::entries) {
        assert(!entry.id.empty() && !entry.en.empty() && !entry.es.empty() && !entry.fr.empty());
        assert(localization::byId(entry.id,UserLanguage::Spanish)==entry.es);
        assert(localization::byId(entry.id,UserLanguage::French)==entry.fr);
        for (std::string_view value : {entry.es, entry.fr}) checkGlyphs(value);
    }
    for(const auto& entry:localization::cinematicEntries)
        for (std::string_view value : {entry.es, entry.fr}) checkGlyphs(value);
    assert(localization::translate("Card C001",UserLanguage::Spanish)=="Tarjeta C001");
    assert(localization::glyph("¿",0).mark=='i');
    assert(localization::glyph("Ñ",0).base=='N');
    assert(localization::glyph("Ç",0).base=='C');
    for (std::string_view character : {"Á","É","Í","Ó","Ú","À","È","Ñ","Ç","¿","¡","’"})
        assert(localization::glyph(character,0).bytes==character.size());
    for (const auto& [character,base,mark] : std::array<std::tuple<std::string_view,char,char>,38>{{
        {"á",'a','a'},{"é",'e','a'},{"í",'i','a'},{"ó",'o','a'},{"ú",'u','a'},
        {"Á",'A','a'},{"É",'E','a'},{"Í",'I','a'},{"Ó",'O','a'},{"Ú",'U','a'},
        {"ñ",'n','t'},{"Ñ",'N','t'},{"ü",'u','u'},{"Ü",'U','u'},
        {"ç",'c','c'},{"Ç",'C','c'},{"à",'a','g'},{"è",'e','g'},
        {"ê",'e','e'},{"â",'a','e'},{"ô",'o','e'},{"û",'u','e'},
        {"À",'A','g'},{"È",'E','g'},{"Ê",'E','e'},{"Â",'A','e'},
        {"Ô",'O','e'},{"Û",'U','e'},{"¿",'?','i'},{"¡",'!','i'},
        {"ö",'o','u'},{"Ö",'O','u'},{"ï",'i','u'},{"Ï",'I','u'},
        {"ë",'e','u'},{"Ë",'E','u'},{"ù",'u','g'},{"Ù",'U','g'}
    }}) {
        const auto g=localization::glyph(character,0);
        const bool matches = g.bytes == character.size() && g.base == base && g.mark == mark;
        if (!matches)
            SDL_Log("Glyph mismatch: %.*s got %c/%c expected %c/%c",int(character.size()),character.data(),g.base,g.mark,base,mark);
        assert(matches);
    }
    assert(localization::translate("ATTENTION:\r\n5M 00S UNTIL EXPLOSION!",UserLanguage::Spanish)==
           "ATENCIÓN:\r\n¡EXPLOSIÓN EN 5M 00S!");
}

void videoPreferences(PortMenuState& start)
{
    choose(start,0);
    assert(start.page()==PortMenuPage::Video && start.rowCount()==6);
    assert(start.label(0)=="ASPECT RATIO : AUTO (16:9)");
    assert(start.label(1)=="RESOLUTION : 320 X 200 (ORIGINAL)");
    start.key(SDL_SCANCODE_RIGHT);
    assert(start.label(0)=="ASPECT RATIO : 4:3");
    start.key(SDL_SCANCODE_LEFT);
    choose(start,1);
    assert(start.label(1)=="RESOLUTION : 853 X 480");
    assert(start.label(2)=="RENDERER : AUTOMATIC");
    choose(start,2);
    assert(start.label(2)=="RENDERER : VORTEX CPU");
    start.key(SDL_SCANCODE_RIGHT);
    assert(start.label(2)=="RENDERER : VORTEX GPU");
    start.key(SDL_SCANCODE_RIGHT);
    assert(start.label(2)=="RENDERER : AUTOMATIC");
    assert(start.label(3)=="VSYNC : UNAVAILABLE");
    assert(start.label(4)=="FIELD OF VIEW : 70");
    choose(start,4); // Enter/click increases FOV just like resolution selection.
    assert(start.label(4)=="FIELD OF VIEW : 75");
    for(int i=0;i<9;++i) start.key(SDL_SCANCODE_RIGHT);
    assert(start.label(4)=="FIELD OF VIEW : 120");
    const float fovRowY=app::menu_detail::rowTop(4,start.rowCount(),true)+app::menu_detail::rowHeight*.5f;
    assert(start.pointerClick(320.f,fovRowY)==PortMenuChoice::None);
    assert(start.label(4)=="FIELD OF VIEW : 60"); // Mouse click wraps at maximum.
    start.key(SDL_SCANCODE_LEFT);
    assert(start.label(4)=="FIELD OF VIEW : 120"); // Left wraps at minimum.
    start.key(SDL_SCANCODE_RIGHT);
    assert(start.label(4)=="FIELD OF VIEW : 60");
    choose(start,5); // VIDEO -> Options
}

void startMenu()
{
    {
        UserSettings external;
        PortMenuState menu(false, external);
        openVideo(menu, false);
        const auto automatic = menu.label(0);
        external.render.preferences.aspectChoice = 4;
        assert(menu.label(0) == automatic);
        menu.key(SDL_SCANCODE_LEFT);
        assert(menu.aspectChoice() == 2);
    }
    UserSettings startSettings;
    PortMenuState start(false,startSettings);
    start.setAvailableVideoModes({{853,480,1.f},{1920,1080,1.f}});
    assert(start.page()==PortMenuPage::Main && start.rowCount()==4);
    assert(start.label(1)=="LOAD GAME");
    assert(start.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::None);
    assert(start.pointerMove(320.f,217.f));
    assert(start.selection()==1);
    assert(!start.pointerMove(320.f,217.f));
    assert(start.pointerClick(320.f,258.f)==PortMenuChoice::None);
    assert(start.page()==PortMenuPage::Options && start.selection()==0);
    assert(start.rowCount()==7 && std::string(start.pageTitle())=="OPTIONS");
    // The submenu is wider and higher than the main-menu selector.
    assert(start.pointerMove(96.f,110.f)==false); // Already on VIDEO.
    assert(start.pointerMove(96.f,156.f));
    assert(start.selection()==1);
    assert(start.pointerMove(320.f,110.f));
    assert(start.label(0)=="VIDEO" && start.label(1)=="AUDIO");
    assert(start.label(2)=="CONTROLS" && start.label(3)=="LANGUAGE");
    assert(start.label(4)=="GAMEPLAY" && start.label(5)=="GRAPHICS" && start.label(6)=="BACK");

    videoPreferences(start);
    choose(start,5); // Options -> Graphics
    assert(start.page()==PortMenuPage::Graphics && start.rowCount()==5);
    assert(start.label(0)=="FISHEYE EFFECT : OFF");
    choose(start,0);
    assert(start.fisheyeEnabled());
    choose(start,1);
    assert(start.label(1)=="FLOOR AND CEILING : OFF");
    assert(start.label(2)=="LIGHTING : ORIGINAL");
    choose(start,2);
    assert(start.label(2)=="LIGHTING : VORTEX");
    start.key(SDL_SCANCODE_RIGHT);
    assert(start.label(2)=="LIGHTING : OFF");
    start.key(SDL_SCANCODE_LEFT);
    assert(start.label(2)=="LIGHTING : VORTEX");
    assert(start.label(3)=="ENHANCED GORE : OFF");
    choose(start,3);
    assert(start.label(3)=="ENHANCED GORE : ON");
    start.key(SDL_SCANCODE_LEFT);
    assert(start.label(3)=="ENHANCED GORE : OFF");
    choose(start,4);
    choose(start,1);
    assert(start.page()==PortMenuPage::Audio && start.rowCount()==2);
    assert(start.label(0)=="MASTER VOLUME : 80");
    start.key(SDL_SCANCODE_LEFT);
    assert(start.label(0)=="MASTER VOLUME : 70");
    for(int i=0;i<15;++i) start.key(SDL_SCANCODE_LEFT);
    assert(start.label(0)=="MASTER VOLUME : 0");
    start.key(SDL_SCANCODE_RETURN);
    assert(start.label(0)=="MASTER VOLUME : 10");
    assert(start.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::None);
    assert(start.page()==PortMenuPage::Options);

    choose(start,2);
    assert(start.page()==PortMenuPage::Controls && start.rowCount()==2);
    assert(start.label(0)=="CONTROL SCHEME : MODERN");
    start.key(SDL_SCANCODE_E);
    assert(start.label(0)=="CONTROL SCHEME : CLASSIC");
    assert(start.key(SDL_SCANCODE_BACKSPACE)==PortMenuChoice::None);
    assert(start.page()==PortMenuPage::Options);

    choose(start,3);
    assert(start.page()==PortMenuPage::Language && start.rowCount()==4);
    assert(start.label(0)=="ENGLISH - SELECTED");
    start.key(SDL_SCANCODE_DOWN); start.key(SDL_SCANCODE_RETURN);
    assert(startSettings.language==UserLanguage::Spanish);
    assert(start.label(1)=="ESPAÑOL - SELECCIONADO");
    start.key(SDL_SCANCODE_DOWN); start.key(SDL_SCANCODE_RETURN);
    assert(startSettings.language==UserLanguage::French);
    assert(start.label(2)=="FRANÇAIS - SÉLECTIONNÉ");
    start.key(SDL_SCANCODE_UP);start.key(SDL_SCANCODE_UP);start.key(SDL_SCANCODE_RETURN);
    assert(startSettings.language==UserLanguage::English);
    start.key(SDL_SCANCODE_ESCAPE);
    assert(start.page()==PortMenuPage::Options);
    choose(start,6);
    assert(start.page()==PortMenuPage::Main);
    assert(start.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::None);
    assert(start.pointerClick(320.f,298.f)==PortMenuChoice::Exit);
}

void videoModes()
{
    // Preview data includes Retina and synthetic internal-resolution modes.
    UserSettings videoSettings;
    PortMenuState video(false,videoSettings);
    video.setDisplaySize(3840,2160);
    video.setAvailableVideoModes({{1920,1080,1.f},{1470,956,2.f}});
    assert(video.videoDimensions()==std::make_pair(320,200));
    openVideo(video, false);
    assert(video.label(0)=="ASPECT RATIO : AUTO (16:9)");
    video.key(SDL_SCANCODE_RIGHT); // manual 4:3
    assert(video.videoDimensions()==std::make_pair(320,200));
    video.key(SDL_SCANCODE_RIGHT); // manual 16:9
    assert(video.videoDimensions()==std::make_pair(320,200));
    video.key(SDL_SCANCODE_RIGHT); // 21:9 fits within desktop
    assert(video.videoDimensions()==std::make_pair(320,200));
    video.setVideoChoices(3,2); // Real Retina mode: 1470x956 at density 2
    assert(video.videoDimensions()==std::make_pair(2940,1912));
    assert(video.label(1)=="RESOLUTION : 2940 X 1912");
    video.setDisplaySize(3024,1964); // Retina displays may not be 16:9.
    video.setVideoChoices(3,0);
    assert(video.videoDimensions()==std::make_pair(320,200));
    assert(video.label(0)=="ASPECT RATIO : AUTO (CUSTOM)");

    // Native maximum is an internal rendering mode, not exclusive fullscreen.
    video.setAvailableVideoModes({{640,400,1.f,false},{3840,2160,1.f,true}});
    video.setVideoChoices(3,2);
    assert(video.selectedVideoMode() && video.selectedVideoMode()->nativeMax);
    assert(video.label(1)=="RESOLUTION : 3840 X 2160 (MAX)");
    video.setVideoChoices(3,0);
    assert(video.videoDimensions()==std::make_pair(320,200));

    UserSettings unavailableSettings;
    PortMenuState unavailable(false,unavailableSettings);
    unavailable.setAvailableVideoModes({{1920,1080,1.f},{3360,1440,1.f}});
    unavailable.setDisplaySize(2560,1600);
    unavailable.setVideoChoices(1,1); // Real SDL 1920x1080 mode
    unavailable.setAppliedVideoSize(2560,1600); // Desktop fallback
    unavailable.setVideoModeAvailable(false);
    assert(!unavailable.videoModeAvailable());
    openVideo(unavailable, false);
    assert(unavailable.label(0)=="ASPECT RATIO : 16:9");
    assert(unavailable.label(1)=="RESOLUTION : 1920 X 1080");
    unavailable.key(SDL_SCANCODE_RIGHT); // 21:9
    assert(unavailable.label(0)=="ASPECT RATIO : 21:9");
    unavailable.key(SDL_SCANCODE_DOWN);
    unavailable.key(SDL_SCANCODE_RIGHT); // 1440p
    assert(unavailable.label(1)=="RESOLUTION : 3360 X 1440");
    unavailable.key(SDL_SCANCODE_LEFT); // 1080p
    assert(unavailable.label(1)=="RESOLUTION : 1920 X 1080");

    UserSettings noModesSettings;
    PortMenuState noModes(false,noModesSettings);
    noModes.setDisplaySize(2940,1912);
    noModes.setAvailableVideoModes({});
    noModes.setVideoChoices(3,99);
    assert(noModes.videoDimensions()==std::make_pair(320,200));
    assert(noModes.label(0)=="NEW GAME"); // no phantom resolution choices
}

void pauseMenu()
{
    UserSettings transitionSettings;
    PortMenuState pause(true,transitionSettings);
    choose(pause,3); // Options from pause.
    choose(pause,3); // Language.
    pause.key(SDL_SCANCODE_DOWN);pause.key(SDL_SCANCODE_RETURN); // Español.
    assert(transitionSettings.language==UserLanguage::Spanish);
    pause.key(SDL_SCANCODE_ESCAPE);pause.key(SDL_SCANCODE_ESCAPE);
    assert(pause.label(0)=="VOLVER AL JUEGO");
    pause.key(SDL_SCANCODE_DOWN);
    assert(pause.key(SDL_SCANCODE_RETURN)==PortMenuChoice::NewGame);
    assert(transitionSettings.language==UserLanguage::Spanish);
    PortMenuState reopenedPause(true,transitionSettings);
    assert(reopenedPause.label(2)=="CARGAR PARTIDA");

    UserSettings gameSettings;
    PortMenuState game(true,gameSettings);
    assert(game.rowCount()==5);
    assert(game.label(0)=="BACK TO GAME");
    assert(game.label(1)=="NEW GAME");
    assert(game.label(4)=="EXIT");
    assert(game.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::Resume);
    assert(game.key(SDL_SCANCODE_RETURN)==PortMenuChoice::Resume);
    assert(game.pointerClick(320.f,158.f)==PortMenuChoice::Resume);
    game.key(SDL_SCANCODE_DOWN);
    assert(game.key(SDL_SCANCODE_RETURN)==PortMenuChoice::NewGame);
    game.key(SDL_SCANCODE_DOWN);game.key(SDL_SCANCODE_DOWN);
    game.key(SDL_SCANCODE_RETURN);
    assert(game.page()==PortMenuPage::Options);
    assert(game.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::None);
    assert(game.page()==PortMenuPage::Main);
    assert(game.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::Resume);
    assert(!game.pointerMove(600.f,300.f));
    assert(game.key(SDL_SCANCODE_DOWN,true)==PortMenuChoice::None);
}

void softwareMenu(const char* fontPath)
{
    vortex::presentation::Display display;
    extremis_test::checkSdl(display.openSurface(640, 400, SDL_PIXELFORMAT_RGBA8888));
    auto* renderer = display.renderer();
    auto* surface = display.surface();
    assert(SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND));
    gameplayTranslations(renderer,surface,nullptr);
    if (fontPath) {
        const original_font::Font font(renderer,std::filesystem::u8path(fontPath));
        gameplayTranslations(renderer,surface,&font);
    }
    UserSettings unsupportedSettings;
    PortMenuState unsupported(true,unsupportedSettings,renderer);
    openVideo(unsupported, true);
    assert(unsupported.pointerClick(320.f,248.f)==PortMenuChoice::None);
    assert(unsupported.label(3)=="VSYNC : OFF" && unsupported.vsyncChangeFailed());
}

void fullscreenVideo()
{
    Window owner(SDL_CreateWindow("Video test", 640, 400, 0), SDL_DestroyWindow);
    assert(owner);
    assert(SDL_SetWindowFullscreen(owner.get(), true));
#ifdef EXTREMIS_VORTEX_GPU
    {
        SDL_Renderer* software = nullptr;
        Window fresh(vortex::gpu::createSoftwarePresentationWindow(owner.get(), &software), SDL_DestroyWindow);
        const Renderer replacement(software, SDL_DestroyRenderer);
        assert(fresh && replacement && SDL_GetWindowID(fresh.get()) != SDL_GetWindowID(owner.get()));
        assert(std::string_view(SDL_GetRendererName(software)) == "software");
        assert(std::string_view(SDL_GetWindowTitle(fresh.get())) == "Video test");
        assert(SDL_GetWindowFlags(fresh.get()) & SDL_WINDOW_FULLSCREEN);
        owner = std::move(fresh);
        assert(SDL_RenderClear(software) && SDL_RenderPresent(software));
    }
#endif
    auto* window = owner.get();
    using platform::sdl::RenderBackend;
    using platform::sdl::requestedBackend;
    assert(requestedBackend(RenderBackend::GPU,"cpu")==RenderBackend::CPU);
    assert(requestedBackend(RenderBackend::CPU,"gpu")==RenderBackend::GPU);
    assert(requestedBackend(RenderBackend::GPU,nullptr)==RenderBackend::GPU);
    assert(requestedBackend(RenderBackend::CPU,"invalid")==RenderBackend::CPU);
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(),"EXTREMIS_RENDER_BACKEND");
    for(auto preference:{RenderBackend::Automatic,RenderBackend::CPU,RenderBackend::GPU}) {
        std::string reason;
        const Renderer selected(platform::sdl::createBackendRenderer(window, preference, nullptr, &reason),
                                SDL_DestroyRenderer);
        assert(selected && !platform::sdl::activeGpuApi(selected.get()));
        assert((preference == RenderBackend::GPU) == !reason.empty());
    }
    const Renderer softwareRenderer(extremis_test::softwareRenderer(window), SDL_DestroyRenderer);
    auto* renderer = softwareRenderer.get();
    assert(renderer);
    assert(SDL_SetRenderVSync(renderer,0));
    int outputWidth=0, outputHeight=0;
    assert(SDL_GetRenderOutputSize(renderer,&outputWidth,&outputHeight));
    UserSettings syncSettings;
    PortMenuState sync(true,syncSettings,renderer);
    openVideo(sync, true);
    int interval=-99;
    assert(SDL_GetRenderVSync(renderer,&interval));
    assert(sync.label(3)==(interval?"VSYNC : ON":"VSYNC : OFF"));
    assert(sync.pointerMove(320.f,248.f) && sync.selection()==3);
    assert(!sync.pointerMove(320.f,270.f)); // Gap before FOV.
    sync.key(SDL_SCANCODE_RIGHT);
    assert(SDL_GetRenderVSync(renderer,&interval) && interval==1);
    assert(sync.label(3)=="VSYNC : ON" && syncSettings.vsync);
    assert(sync.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::None);
    assert(sync.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::None);
    assert(sync.key(SDL_SCANCODE_ESCAPE)==PortMenuChoice::Resume);
    PortMenuState reopened(true,syncSettings,renderer);
    openVideo(reopened, true);
    assert(reopened.label(3)=="VSYNC : ON");
    assert(reopened.pointerClick(320.f,248.f)==PortMenuChoice::None);
    assert(SDL_GetRenderVSync(renderer,&interval) && interval==0);
    assert(reopened.label(3)=="VSYNC : OFF");
    assert(reopened.label(2)=="RENDERER : AUTOMATIC" && !syncSettings.vsync);
    assert(reopened.label(5)=="BACK");
    assert(reopened.videoDimensions()==std::make_pair(320,200));
    int width=0, height=0;
    assert(SDL_GetRenderOutputSize(renderer,&width,&height));
    assert((SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)!=0);
    assert(width==outputWidth && height==outputHeight);
}

} // namespace

int main(int argc, char** argv)
{
#ifdef EXTREMIS_VORTEX_GPU
    if (argc == 2 && std::string_view(argv[1]) == "--backend-startup") {
        backendStartup();
        return 0;
    }
#endif
    translations();
    assert(argc == 2 || argc == 3);
    startMenu();
    videoModes();
    pauseMenu();
    softwareMenu(argc == 3 ? argv[2] : nullptr);
    assert(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    const extremis_test::SdlSession video(SDL_INIT_VIDEO);
    fullscreenVideo();
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    persistence(argv[1]);
}
