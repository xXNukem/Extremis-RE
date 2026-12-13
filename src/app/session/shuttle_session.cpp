#include "app/session/shuttle_session.h"
#include "extremis/cinematics/detail/level22_door.h"
#include "extremis/cinematics/playback_result.h"
#include "extremis/gameplay/player/player_inventory.h"

#include <algorithm>
#include <optional>

namespace shuttle {
namespace {
constexpr extremis::cinematics::detail::Level22Door boardingDoor{38, 45};
constexpr int boardingCard = 0x2005;
constexpr unsigned requiredSecurities = 16;
} // namespace

ItemSession::Travel arrival() { return {22,{1,320,300,0},std::nullopt}; }

void Session::answer(bool yes,const player::Inventory& inventory,const ItemSession& items) {
    if(step_==Step::MissingCard || step_==Step::Securities) { step_=Step::Refused; return; }
    if(step_!=Step::Boarding && step_!=Step::Start) return;
    if(!yes) { step_=Step::Refused; return; }
    if(step_==Step::Boarding) { step_=Step::Start; return; }
    const auto& cards = inventory.cards();
    if (std::find(cards.begin(), cards.end(), boardingCard) == cards.end()) step_ = Step::MissingCard;
    else if (items.completedSecurities() != requiredSecurities) step_ = Step::Securities;
    else step_ = Step::Flight;
}
std::optional<ItemSession::Travel> Session::complete(StartupCreditsResult result,ItemSession& items) {
    if(step_!=Step::Flight || result!=StartupCreditsResult::Continue) return {};
    items.finishEvacuation();step_=Step::Arrived;return arrival();
}

unsigned doorFade(const game_lab::Level& level, unsigned sector)
{
    return boardingDoor.fade(level, sector);
}

bool trigger(game_lab::Level& level, unsigned sector)
{
    return boardingDoor.trigger(level, sector);
}

Step Session::step() const
{
    return step_;
}
} // namespace shuttle
