#pragma once
#include <cstdint>
#include <vortex/core/frame_sequence.h>
#include <filesystem>
#include <vector>
#include "extremis/resources/spr_format.h"
#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/resources/anm_format.h"
#include "extremis/resources/texture_bank.h"
#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace interaction {
enum class Screen { Code, Supply, Weapon, Cards, Reader, Plan, Codes, Inventory, Elevator };
// The two rows end in erase and enter. Exit is drawn below the keys.
inline constexpr unsigned keypadColumns = 7;
inline constexpr unsigned keypadErase = keypadColumns - 1;
inline constexpr unsigned keypadEnter = 2 * keypadColumns - 1;
inline constexpr unsigned keypadExit = keypadEnter + 1;
inline constexpr vortex::TimedFrames pickupClip{5,33,160};

enum class Consumable { Injector, Oxygen };
// EXE 0x14917 waits for a counter strictly greater than 16 or 20.
constexpr vortex::TimedFrames useClip(Consumable item)
{
    return item == Consumable::Injector ? vortex::TimedFrames{10,17,160} : vortex::TimedFrames{8,21,160};
}

enum class Phase { Ready, Opening, HandIn, CodeResult, HandOut, PanelSlide, PanelZoom,
                   Shutters, ContentExpand, ContentMove, ContentReveal, Closing,
                   CardInsert, CardCheck, CardResult, CardWithdraw, MovieIn, Movie, MovieOut };
constexpr bool isMovie(Phase phase)
{
    return phase==Phase::MovieIn || phase==Phase::Movie || phase==Phase::MovieOut;
}
struct State {
    Phase phase = Phase::Ready;
    unsigned frame = 0;
    double movieSeconds = 0;
    std::optional<Consumable> consumable; // Mode -2 uses the Movie phase without pickup fades.
    bool contentTaken = false;
    bool codeAccepted = false, cardAccepted = false;
    Screen screen = Screen::Code;
    std::uint16_t contents = 0;
    unsigned selection = 0;
    std::string entered, notice;
    std::array<int,3> cards{-1,-1,-1};
    bool blinkVisible = true;
    bool replacing = false;
    bool multipleWeapons = false;
    std::vector<player::Offer> offers;
    unsigned offerIndex = 0;
    unsigned transfer = 100;
    std::optional<unsigned> pressedKey;
    std::array<int,2> injectors{-1,-1};
    bool fullHealth = false;
    int oxygenReserve = -1;
    int activeOxygen = 0;
    bool oxygenUsable = false;
    int batteryCharge = -1;
    player::BatteryMode batteryMode = player::BatteryMode::Off;
    bool inventoryUse = false;
    unsigned useSelection = 0;
    unsigned lastInventoryAction() const
    {
        return selection == 0 || (selection == 2 && injectors[0] > 0 && injectors[1] > 0) ? 2 : 1;
    }
    unsigned fingerPhase = 0;
    bool elevator = false;
    unsigned elevatorIndex = 0;
    // Current panel location, also used to highlight the departure cabin.
    unsigned elevatorZone = 0, elevatorSector = 0;
    std::string zoneName = "C200";
    int mine = -1;
    bool securityPanel = false;
    bool codeReader = false;
    unsigned codeIndex = 0;
    std::optional<unsigned> codeZone; // Actual target shown on the current terminal page.
};
struct Point { int x = -1, y = -1; };
// Logical 320x200 coordinates. Only visible controls can be confirmed by a click.
std::optional<unsigned> hitTest(const State& state, Point point);
struct Resources {
    anm_format::Animation pickupMovie, injectorMovie, oxygenMovie;
    const anm_format::Animation& movie(Consumable item) const
    {
        return item == Consumable::Injector ? injectorMovie : oxygenMovie;
    }
    std::vector<spr_format::Image> keyboard, supplies, weapons, inventory, letters, reader, plan, codes, elevator;
    std::vector<spr_format::Image> supplyDoor, supplyOpening, weaponDoor, weaponOpening, planDoor;
    std::vector<std::uint8_t> smallFont, tinyFont;
    std::array<wall_textures::Rgb,256> palette{};
};
Resources load(const std::filesystem::path& directory);
class Renderer {
public:
    explicit Renderer(Resources resources);
    // Borrow the live setting so changing it during a modal updates the next frame.
    void setSimplifiedNamesPreference(const bool* enabled) { simplifiedNamesPreference_ = enabled; }
    bool hasMovie(Consumable item) const { return !resources_.movie(item).frames.empty(); }
    bool draw(std::vector<std::uint32_t>& pixels, const State& state) const;
private:
    void image(std::vector<std::uint32_t>& pixels, const spr_format::Image& sprite,
               int x, int y, bool transparent = true, int clipTop = 0, int clipBottom = 200,
               int clipLeft = 0, int clipRight = 320) const;
    void smallText(std::vector<std::uint32_t>& pixels, std::string_view text, int x, int y, bool tiny = false) const;
    bool simplified() const { return simplifiedNamesPreference_ && *simplifiedNamesPreference_; }
    const bool* simplifiedNamesPreference_ = nullptr;
    void cardRow(std::vector<std::uint32_t>& pixels, const State& state, int card, unsigned row) const;
    void markRow(std::vector<std::uint32_t>& pixels, int y) const;
    void menuText(std::vector<std::uint32_t>& pixels, std::string_view text, int y) const;
    struct ContentPosition {
        int startX, startY, moveX, moveY;
        int displayX, displayY, revealX, revealY;
    };
    static const ContentPosition* contentPosition(bool weapon, unsigned kind);
    // At two or more pixels per frame these sprites are fully outside the
    // 200-row canvas by frame 200, even with the largest validated anchor.
    // Cap extrapolated motion before converting to signed pixel coordinates.
    static constexpr int travelFrame(unsigned frame) { return frame < 200 ? int(frame) : 200; }
    void panelTransition(std::vector<std::uint32_t>& pixels, const State& state) const;
    void panelDoor(std::vector<std::uint32_t>& pixels, const State& state) const;
    bool animateContent(std::vector<std::uint32_t>& pixels, const State& state) const;
    void movie(std::vector<std::uint32_t>& pixels, const State& state) const;
    bool sequence(std::vector<std::uint32_t>& pixels, const State& state) const;
    void shutters(std::vector<std::uint32_t>& pixels, const State& state) const;
    void scaled(std::vector<std::uint32_t>& pixels, const spr_format::Image& sprite,
                int x, int y, int width, int height) const;
    void reader(std::vector<std::uint32_t>& pixels, const State& state) const;
    void code(std::vector<std::uint32_t>& pixels, const State& state, bool interactive = true) const;
    void yesNo(std::vector<std::uint32_t>& pixels, const State& state) const;
    void transferChoices(std::vector<std::uint32_t>& pixels, const State& state,
                         const player::Offer& offer) const;
    void takeQuestion(std::vector<std::uint32_t>& pixels, const State& state,
                      const std::vector<spr_format::Image>& bank) const;
    void supply(std::vector<std::uint32_t>& pixels, const State& state, bool weapon) const;
    const std::vector<spr_format::Image>& inventoryBackdrop(std::vector<std::uint32_t>& pixels) const;
    void cardIcon(std::vector<std::uint32_t>& pixels, const std::vector<spr_format::Image>& bank,
                  int card, unsigned row) const;
    void inventoryActions(std::vector<std::uint32_t>& pixels, const State& state, unsigned section) const;
    void injectorStatus(std::vector<std::uint32_t>& pixels, const State& state,
                        const std::vector<spr_format::Image>& bank) const;
    void inventory(std::vector<std::uint32_t>& pixels, const State& state) const;
    void cards(std::vector<std::uint32_t>& pixels, const State& state) const;
    Resources resources_;
    std::array<std::vector<spr_format::Image>,2> localizedInventory_;
    std::array<std::uint32_t,256> colors_{};
};
std::optional<std::uint8_t> codeChecksum(std::string_view code);
std::string cardName(int packed);
}
