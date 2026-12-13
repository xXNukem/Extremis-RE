#include "test_check.h"
#include "extremis/ui/enhanced_map.h"
#include "extremis/ui/original_map.h"
#include "extremis/resources/game_lab.h"
#include "extremis/ui/localization.h"
#include "extremis/ui/utf8_glyph.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {
using extremis_test::check;
std::vector<std::uint8_t> fontFixture() {
    std::vector<std::uint8_t> font(634);
    font[0]=3;font[1]=8;
    std::fill(font.begin()+2,font.begin()+98,255);
    for(unsigned c='A';c<='Z';++c) font[2+c-32]=0;
    for(int row=0;row<8;++row) font[98+row]=224;
    return font;
}
game_lab::Level fullLevel() {
    game_lab::Level level;
    game_lab::Sector first{};
    first.vertices={{0,0},{1000,0},{1000,1000},{0,1000}};
    first.walls={{0,1,0,0},{1,2,0,0},{2,3,0,0},{3,0,0,0}};
    first.polygons.push_back({{0,1,2,3},0,{}});
    game_lab::Sector second{};
    second.vertices={{10000,0},{11000,0},{11000,1000},{10000,1000}};
    second.walls=first.walls;
    second.polygons.push_back({{0,1,2,3},0,{}});
    level.sectors={first,second};
    return level;
}
void markerFamilies() {
    auto level=fullLevel();
    level.sectors[0].vertices={{10,10},{10,110},{200,10},{200,110},{400,10},{400,110},
                               {600,10},{600,110},{800,10},{800,110},{900,10},{900,110}};
    level.sectors[0].walls={{0,1,0x3001,0},{2,3,0x3100,0xffff},{4,5,0x3200,0xffff},
                            {6,7,0x3300,0},{8,9,0x3400,0},{10,11,0x3600,0}};
    level.sectors[1].walls.push_back({0,1,0x3500,0});
    // Keep only panels with two valid endpoints and a facing direction.
    level.sectors[1].walls.push_back({0,1,0x1000,0});
    level.sectors[1].walls.push_back({125,0,0x3100,0});
    level.sectors[1].walls.push_back({0,4,0x3000,0});
    level.sectors[1].walls.push_back({1,1,0x3000,0});
    const auto markers=enhanced_map::landmarks(level);
    using Kind=enhanced_map::LandmarkKind;
    check(markers.size()==7,"Not all original interactive families were identified");
    check(markers[0].kind==Kind::Elevator && markers[1].kind==Kind::WeaponLocker &&
          markers[2].kind==Kind::SupplyLocker && markers[3].kind==Kind::Reader &&
          markers[4].kind==Kind::Security && markers[5].kind==Kind::Terminal &&
          markers[6].kind==Kind::Reader,"Panel families classified incorrectly");
    check(markers[0].sector==0 && markers[0].wall==0 && markers[0].x>10 &&
          markers[0].y==60,"Panel face side or centre is wrong");
    check(markers[1].wall==1 && markers[1].x>200,
          "Empty weapon lockers must remain marked and use facing side");
    const auto font=fontFixture();
    std::vector<std::uint32_t> pix(64000,0);
    check(enhanced_map::Renderer{}.draw(pix,level,{0,{500,500,0},false},font),
          "Map with all interactive families failed to draw");
    check(std::find(pix.begin(),pix.end(),0xe7ffc0ff)!=pix.end(),"Elevator marker not highlighted");
    check(std::find(pix.begin(),pix.end(),0xb9f9a0ff)!=pix.end(),"Weapon locker marker not highlighted");
    check(std::find(pix.begin(),pix.end(),0x9debb4ff)!=pix.end(),"Supply locker marker not highlighted");
    check(std::find(pix.begin(),pix.end(),0xcbff9bff)!=pix.end(),"Security marker not highlighted");
}
void localizedAndSeparatedMarkers() {
    struct Codes {
        localization::Language language;
        std::array<const char*,6> codes,names;
        const char* zone;
    };
    const std::array<Codes,3> translations{{
        {localization::Language::English,{"EL","WE","SU","TE","RE","SE"},
            {"ELEVATOR","WEAPONS","SUPPLIES","TERMINAL","READER","SECURITY PANEL"},"ZONE"},
        {localization::Language::Spanish,{"AS","AR","SU","TE","LE","PS"},
            {"ASCENSOR","ARMAS","SUMINISTROS","TERMINAL","LECTOR","PANEL DE SEGURIDAD"},"ZONA"},
        {localization::Language::French,{"AS","AR","RA","TE","LE","SE"},
            {"ASCENSEUR","ARMES","RAVITAILLEMENT","TERMINAL","LECTEUR","PANNEAU DE SÉCURITÉ"},"ZONE"}
    }};
    const std::array<const char*,6> keys{{"map.marker_elevator","map.marker_weapons",
        "map.marker_supplies","map.marker_terminal","map.marker_reader","map.marker_security"}};
    const std::array<const char*,6> nameKeys{{"map.name_elevator","map.name_weapons",
        "map.name_supplies","map.name_terminal","map.name_reader","map.name_security"}};
    for(const auto& translation:translations) {
        for(std::size_t i=0;i<keys.size();++i) {
            check(localization::byId(keys[i],translation.language)==translation.codes[i],
                  "A marker abbreviation was not localized");
            const auto name=localization::byId(nameKeys[i],translation.language);
            check(name==translation.names[i],"Legend must use the full translated item name");
            const std::string label=std::string(translation.codes[i])+" "+std::string(name);
            std::size_t letters=0;
            for(std::size_t j=0;j<label.size();) {j+=localization::glyph(label,j).bytes;++letters;}
            check(letters<=24,"A complete localized legend does not fit its 96px column");
        }
        check(localization::byId("map.enhanced_zone",translation.language)==translation.zone,
              "Zone title is not localized");
    }
    auto level=fullLevel();
    auto& sector=level.sectors[0];
    sector.vertices.clear();sector.walls.clear();sector.polygons.clear();
    // Small adjacent panels project to the same few screen pixels. Duplicates
    // must aggregate; different kinds must receive separated readable badges.
    for(int i=0;i<16;++i) {
        const auto x=std::uint16_t(300+i*14);
        const auto v=std::uint16_t(sector.vertices.size());
        sector.vertices.push_back({x,100});sector.vertices.push_back({x,140});
        const std::uint16_t family=(i%3==0?0x3100:i%3==1?0x3200:0x3000);
        sector.walls.push_back({v,std::uint16_t(v+1),family,0});
    }
    const Camera camera{600,650,0};
    const auto badges=enhanced_map::layoutBadges(level,camera);
    check(!badges.empty() && badges.size()<sector.walls.size(),"Adjacent same-kind markers did not cluster");
    unsigned count=0;
    for(std::size_t i=0;i<badges.size();++i) {
        const auto& a=badges[i];count+=a.count;
        check(a.x-a.radiusX>19 && a.x+a.radiusX<299 &&
              a.y-a.radiusY>31 && a.y+a.radiusY<170,"Badge left the map area");
        for(std::size_t j=0;j<i;++j) {
            const auto& b=badges[j];
            check(std::abs(a.x-b.x)>a.radiusX+b.radiusX+2 ||
                  std::abs(a.y-b.y)>a.radiusY+b.radiusY+2,
                  "Two marker badges overlap");
        }
    }
    check(count==16,"Nearby panels were lost while resolving marker collisions");
    const auto font=fontFixture();
    for(auto language:{localization::Language::English,localization::Language::Spanish,
                       localization::Language::French}) {
        const localization::ScopedLanguage languageScope(language);
        std::vector<std::uint32_t> pixels(64000);
        check(enhanced_map::Renderer{}.draw(pixels,level,{0,camera,false},font),
              "Translated clustered map failed to render");
        // Both legend rows render outside the map's 177px border, including
        // the rightmost translated security label, without clipping.
        for(int y:{182,191}) {
            check(pixels[std::size_t(y)*320+18]!=0x07130bff &&
                  pixels[std::size_t(y)*320+210]!=0x07130bff,
                  "A complete legend row or third column was omitted");
        }
    }
}
void mapRendering() {
    enhanced_map::Renderer renderer;
    const auto level=fullLevel();
    const auto font=fontFixture();
    std::vector<std::uint32_t> east(64000,0),north(64000,0),copy(64000,0);
    original_map::State state{0,{500,500,0},false};
    check(renderer.draw(east,level,state,font),"Full map draw failed");
    const auto wall=std::uint32_t(0x74e796ff);
    std::size_t leftWalls=0,rightWalls=0;
    for(int y=31;y<171;++y) for(int x=19;x<300;++x) {
        if(east[std::size_t(y)*320+x]==wall) {
            leftWalls+=x<160;rightWalls+=x>=160;
        }
    }
    check(leftWalls>0 && rightWalls>0,"Entire level was not rendered on both sides");
    check(original_map::zoneCode(0)=="C200" && original_map::zoneCode(29)=="G629" &&
          original_map::zoneCode(30).empty(),"Not using the original 30 DOS zone codes");
    check(east[12*320+18]==0x9dfaabff,"Original interface font was not used for the zone code");
    // The logical map covers all 320x200 pixels, independent of the helmet stencil.
    check(east[187*320+3]==0x07130bff && east[187*320+316]==0x07130bff,
          "Enhanced frame was not fully repainted at the lower corners");
    check(renderer.draw(copy,level,state,font) && copy==east,"Map rendering is not deterministic");
    state.markerVisible=true;
    check(renderer.draw(copy,level,state,font) && copy==east,"Enhanced direction arrow must not blink");
    state.camera.angle=1.5707963267948966;
    check(renderer.draw(north,level,state,font) && north!=east,"Player arrow did not rotate");
    auto unchanged=east;
    state.zone=1;
    check(!renderer.draw(unchanged,level,state,font) && unchanged==east,"Zone mismatch changed framebuffer");
    state.zone=0;state.camera.angle=std::numeric_limits<double>::quiet_NaN();
    check(!renderer.draw(unchanged,level,state,font) && unchanged==east,"Invalid angle changed framebuffer");
    state.camera.angle=0;
    game_lab::Level empty;
    check(!renderer.draw(unchanged,empty,state,font) && unchanged==east,"Empty geometry changed framebuffer");
    check(!renderer.draw(unchanged,level,state,{}) && unchanged==east,"Invalid font changed framebuffer");
    std::cout<<"Full level, DOS zone titles, interactive markers, original font, stable arrow and 320x200 full repaint passed.\n";
}
}
int main() {try {markerFamilies();localizedAndSeparatedMarkers();mapRendering();} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;} }
