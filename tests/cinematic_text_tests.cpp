#include "extremis/ui/cinematic_text.h"
#include "extremis/ui/localization.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
void languageLifetime()
{
    using localization::Language;
    using localization::ScopedLanguage;
    const auto* previous = localization::activeLanguage;
    {
        auto setting = Language::Spanish;
        const ScopedLanguage outer(setting);
        if (localization::current() != Language::Spanish)
            throw std::runtime_error("Language setting was ignored");
        setting = Language::French;
        if (localization::current() != Language::French)
            throw std::runtime_error("Language setting was copied");

        struct Cancel {};
        try {
            const auto temporary = Language::English;
            const ScopedLanguage inner(temporary);
            if (localization::current() != Language::English)
                throw std::runtime_error("Nested language setting was ignored");
            throw Cancel{};
        } catch (const Cancel&) {
            if (localization::activeLanguage != &setting)
                throw std::runtime_error("Failed to restore language after cancellation");
        }
    }
    if (localization::activeLanguage != previous)
        throw std::runtime_error("Language outlived its setting");
}

void glyphTables()
{
    constexpr std::string_view basic = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz:-?!',.";
    constexpr std::string_view extended = "\x85\x82\x8a\x88\x93\x96\x97";
    constexpr std::string_view casque = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789?!'.,:-\xff";
    for (unsigned byte = 0; byte < 256; ++byte) {
        const auto c = static_cast<unsigned char>(byte);
        const auto at = [&](std::string_view table, int offset) {
            const auto index = table.find(char(c));
            return index == table.npos ? -1 : offset + int(index);
        };
        const int standard = at(basic, 0);
        const int movie = standard < 0 ? at(extended, 69) : standard;
        if (localization::basicGlyph(c) != standard || localization::movieGlyph(c) != movie ||
            localization::casqueGlyph(c) != at(casque, 42))
            throw std::runtime_error("Wrong sprite for byte " + std::to_string(byte));
    }
}

void localizedGlyphs()
{
    const auto expect = [](std::string_view text, unsigned char base, char mark, unsigned bytes) {
        const auto g = localization::glyph(text, 0);
        if (g.base != base || g.mark != mark || g.bytes != bytes)
            throw std::runtime_error("Localized glyph or byte advance changed");
    };
    expect("é", 'e', 'a', 2);
    expect("Ê", 'E', 'e', 2);
    expect("ñ", 'n', 't', 2);
    expect("Ü", 'U', 'u', 2);
    expect("œ", 'o', 'l', 2);
    expect("’", '\'', 0, 3);
    // The existing font maps uppercase Ò only. Unmapped pairs advance together.
    expect("Ò", 'O', 'e', 2);
    expect("ò", '?', 0, 2);
    expect("\xc3", '?', 0, 1);
}

void promptOrigins()
{
    std::vector<spr_format::Image> font(11);
    auto& a = font[10];
    a = {162, 1, 0, 0, std::vector<std::uint8_t>(162, 1)};
    a.indices[0] = 2;
    std::vector<std::uint8_t> canvas(320 * 200);
    localization::drawPromptLabel(canvas, font, "AA", {}, 0, 1, true);
    localization::drawPromptLabel(canvas, font, "AA", {}, 1, 2, false);
    if (canvas[0] != 2 || canvas[163] != 0 || canvas[320] != 1 || canvas[320 + 160] != 2)
        throw std::runtime_error("The radio and boarding prompts have different native origins");
}

void checkOriginalFonts(const std::filesystem::path& data)
{
    using namespace localization;
    const auto intro=spr_format::load(data/"CON_VUET.SPR");
    const auto comm=spr_format::load(data/"CON_VISA.SPR");
    const auto shuttle=spr_format::load(data/"NAV_INST.SPR");
    const auto over=spr_format::load(data/"TYPOOVER.SPR");
    const auto credits=spr_format::load(data/"CASQUE.SPR");
    const auto map=[](unsigned char c)->int {
        if(c>='0'&&c<='9') return c-'0';
        if(c>='A'&&c<='Z') return c-'A'+10;
        if(c>='a'&&c<='z') return c-'a'+36;
        constexpr std::string_view punctuation = ":-?!',.";
        const auto index = punctuation.find(static_cast<char>(c));
        return index == punctuation.npos ? -1 : static_cast<int>(index) + 62;
    };
    std::vector<std::uint8_t> canvas(64000);
    for(auto language:{Language::Spanish,Language::French}) {
        for(auto id:{"intro.pseq3.body","intro.pseq6.body"})
            if(!drawIndexed(canvas,intro,cinematicById(id,language),1,1,10,10,310,195,11,map,true))
                throw std::runtime_error(std::string("Intro text does not fit: ")+id);
        for(unsigned page=2;page<=7;++page) {
            const auto id="comm.page.0"+std::to_string(page);
            if(!drawIndexed(canvas,comm,cinematicById(id,language),1,1,96,19,256,151,6,map))
                throw std::runtime_error("Communication does not fit: "+id);
        }
        for(auto id:{"shuttle.script.01","shuttle.script.03"}) {
            std::string script="-------------------\r  ";
            const auto translated=cinematicById(id,language);
            for(std::size_t j=0;j<translated.size();++j) {
                if(j+2<translated.size() && translated.substr(j,3)==" / ") {script+="\r  ";j+=2;}
                else script+=translated[j];
            }
            script+="\r-------------------";
            if(!drawIndexed(canvas,shuttle,script,1,1,125,5,310,90,5,map))
                throw std::runtime_error(std::string("Shuttle text does not fit: ")+id);
        }
        for(unsigned i=1;i<=8;++i) {
            const auto id="ending.game_over.line.0"+std::to_string(i);
            const auto line=cinematicById(id,language);
            if(line.empty()) continue;
            if(measureIndexed(over,line,map)>320 ||
               !drawIndexed(canvas,over,line,1,1,0,60+10*int(i-1),320,70+10*int(i-1),10,map))
                throw std::runtime_error("Game Over line does not fit: "+id);
        }
        if(language==Language::Spanish) for(unsigned i=1;i<=4;++i) {
            const auto id="intro.who.0"+std::to_string(i);
            const auto creditMap=[](unsigned char c)->int {
                if(c>='a'&&c<='z') c=static_cast<unsigned char>(c-'a'+'A');
                return c>='A'&&c<='Z'?42+c-'A':-1;
            };
            if(measureIndexed(credits,cinematicById(id,language),creditMap)>320)
                throw std::runtime_error("Credit label does not fit: "+id);
        }
    }
}

} // namespace

int main(int argc,char** argv) {
    try {
        languageLifetime();
        glyphTables();
        localizedGlyphs();
        promptOrigins();
        using localization::Language;
        using localization::cinematicById;
        for(auto language:{Language::Spanish,Language::French}) {
            if(!cinematicById("comm.page.01",language).empty() ||
               !cinematicById("shuttle.script.02",language).empty() ||
               !cinematicById("shuttle.script.04",language).empty())
                throw std::runtime_error("Unverified prose was translated");
            if(!cinematicById("intro.pseq3.body",Language::English).empty())
                throw std::runtime_error("English original must remain external");
        }
        if (argc == 2) checkOriginalFonts(argv[1]);
        std::cout<<"Cinematic localization and original font bounds passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
