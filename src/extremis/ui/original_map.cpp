#include "extremis/ui/original_map.h"
#include "extremis/ui/campaign_names.h"

#include "extremis/ui/interface_font.h"
#include "extremis/world/original_travel.h"

#include <vortex/core/graphics/indexed_palette.h>
#include <vortex/core/graphics/frame_operations.h>
#include <vortex/core/graphics/indexed_blit.h>
#include "vortex/core/math/heading.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace original_map {
namespace {
void validate(const Resources& r)
{
    if (r.maps.size()!=levelCount || r.compass.size()!=10)
        throw std::runtime_error("Expected 30 MAP and 10 BOUSSOLE images");
    for (const auto* bank:{&r.maps,&r.compass}) for (const auto& s:*bank)
        if (!s.fits(320, 200)) throw std::runtime_error("Invalid original map image");
    if (r.compass[0].width!=32 || r.compass[0].height!=32 ||
        r.compass[9].width!=3 || r.compass[9].height!=3)
        throw std::runtime_error("Invalid original compass dimensions");
    for (unsigned i = 1; i < 9; ++i) {
        const int size = i % 2 ? 7 : 6;
        if (r.compass[i].width != size || r.compass[i].height != size)
            throw std::runtime_error("Invalid compass direction image");
    }
    interface_font::validate(r.font,8);
}
// EXE file 0x60ef and 0x1a58b; zero-based direction, one-based sprite ID = direction+2.
static_assert(interaction::original::codes.size() == levelCount);
constexpr int compassOffsets[8][2]={{20,12},{18,8},{13,5},{8,8},{6,12},{8,18},{13,19},{20,18}};
}
std::string_view zoneCode(unsigned zone)
{
    return zone < levelCount ? interaction::original::codes[zone].zone : std::string_view{};
}
Resources load(const std::filesystem::path& directory)
{
    Resources r;
    r.maps=spr_format::load(directory/"MAP.SPR");
    r.compass=spr_format::load(directory/"BOUSSOLE.SPR");
    r.palette=wall_textures::loadPalette(directory/"PAL_DI.PAL");
    r.font=interface_font::load(directory/"TYPO_3X8.BIN",8);
    validate(r);
    return r;
}
std::optional<Placement> placement(int width, int height, const Camera& camera)
{
    if (width<1 || width>320 || height<1 || height>200 ||
        !std::isfinite(camera.x) || !std::isfinite(camera.y) || !std::isfinite(camera.angle) ||
        camera.x<0 || camera.y<0 || camera.x>65535 || camera.y>65535) return {};
    const auto angle=vortex::quantizedHeading(camera.angle,720);
    const int x=((320-width)/2)&~1, y=((200-height)/2)&~1;
    return Placement{x,y,x+4*int(std::floor(camera.x/200))+1,
        y+height-4*int(std::floor(camera.y/200))-4,vortex::headingSector(angle,720,8)};
}
Renderer::Renderer(Resources resources):resources_(std::move(resources))
{
    validate(resources_);
    colors_=vortex::palette::pack(resources_.palette);
    constexpr unsigned maxSum = 3 * 63;
    backdrop_.reserve(maxSum + 1);
    for (unsigned sum = 0; sum <= maxSum; ++sum) backdrop_.push_back(backdropColor(sum));
}
void Renderer::image(std::vector<std::uint32_t>& pixels, const spr_format::Image& s, int x, int y) const
{
    vortex::IndexedMaterial material{s.indices.data(),s.width,s.height,colors_.data(),nullptr,0};
    vortex::composeIndexed(material,s.width,{0,0,s.width,s.height},
                           pixels.data(),320,200,320,{x,y,s.width,s.height});
}
bool Renderer::draw(std::vector<std::uint32_t>& pixels, const State& state,bool preserveWorld,
                    bool simplifiedNames) const
{
    if (pixels.size()!=320*200 || state.zone>=levelCount) return false;
    const auto& map=resources_.maps[state.zone];
    const auto p=placement(map.width,map.height,state.camera);
    if (!p) return false;
    // EXE 0xa6d1: 255-floor((R6+G6+B6)/6), with 255 replaced by 254.
    // The existing port frame is RGBA: quantize its components to VGA for this backdrop only.
    vortex::applyChannelSumPalette(pixels,63,backdrop_,preserveWorld,1);
    image(pixels,map,p->x,p->y);
    if (state.markerVisible) image(pixels,resources_.compass[9],p->markerX,p->markerY);
    image(pixels,resources_.compass[0],8,16);
    image(pixels,resources_.compass[p->direction+1],
          8+compassOffsets[p->direction][0],16+compassOffsets[p->direction][1]);
    interface_font::draw(pixels,resources_.font,colors_[102],
                         simplifiedNames ? campaign_names::level(state.zone) : "ZONE "+std::string(zoneCode(state.zone)),6,52);
    return true;
}
}
