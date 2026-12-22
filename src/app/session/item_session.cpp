#include "app/session/item_session.h"

#include "extremis/audio/game_audio.h"
#include "extremis/gameplay/player/player_inventory.h"
#include "extremis/gameplay/player/survival_session.h"
#include "extremis/world/door_control.h"
#include "extremis/world/original_travel.h"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

std::optional<ItemSession::Travel> ItemSession::takeTravel() { return std::exchange(travel_,std::nullopt); }

bool ItemSession::takeBombPlacement() { return std::exchange(bombPlacement_, false); }

void ItemSession::storePanelContents(game_lab::Level& level) const
{
    if (world_ && level.zoneIndex == zone_) world_->storePanelContents(level);
}

void ItemSession::load(const game_lab::Level& level)
{
    if (level.zoneIndex>=plans_.size()) throw std::runtime_error("Invalid map zone");
    animation_={}; planClock_={}; resumeAnimation_=false; pendingCard_.reset();
    sectorCount_ = level.sectors.size();
    zone_=level.zoneIndex; travel_.reset(); bombPlacement_=false;
    world_.emplace(level); accessCode_=level.accessCode;
    codeTargets_=level.codeTargets;
    interface_.reset();
    panel_.reset();
    clearInput();
    SDL_Log("I: toggle inventory; E: interact/confirm; WASD/arrows: navigate; Z: heal; X: oxygen; Escape: cancel zone keypad or open port menu; Backspace: close interface.");
}
bool ItemSession::modal() const { return interface_.has_value(); }
bool ItemSession::planTransferred() const { return planTransferred(zone_); }
bool ItemSession::planTransferred(unsigned zone) const { return zone<plans_.size() && plans_[zone]; }
void ItemSession::resetPlans()
{
    plans_.fill(false);
    authorizedZones_.fill(false);
    securities_.fill(false);
    selfDestruction_=SelfDestruction{};
    completedSecurities_=0;
}
bool ItemSession::securitiesComplete() const {
    return std::all_of(securities_.begin(),securities_.end(),[](bool disabled){return disabled;});
}
bool ItemSession::updateSelfDestruction(std::uint16_t ticks,bool simulationActive) {
    // Once armed in level22, the original event persists across level loads.
    return selfDestruction_.update(ticks,simulationActive && !busy());
}
#ifdef EXTREMIS_DEBUG_MENU
void ItemSession::debugCompleteSecurities() {
    if(zone_==21) { securities_.fill(true);completedSecurities_=16;selfDestruction_.activate(); }
}
void ItemSession::debugShortenDestruction() {
    if(securitiesComplete()) selfDestruction_.debugShorten();
}
#endif
void ItemSession::discardRequests()
{
    action_ = Action::None;
    inventoryRequested_ = take_ = injector_ = oxygen_ = false;
}

void ItemSession::clearInput()
{
    discardRequests();
    keysDown_.clear();
}
const interaction::State* ItemSession::interfaceState() const { return interface_?&*interface_:nullptr; }
void ItemSession::setAvailable(bool available)
{
    available_=available;
    if (!available) {
        interface_.reset();
        discardRequests();
    }
}

void ItemSession::open(std::size_t index, SurvivalSession& player, GameAudio& audio,
                       DoorControl* security, bool ignoreLockerCodes)
{
    if (!available_) return;
    const auto& panel = world_->panels()[index];
    const unsigned id = panel.contents & 0xff;
    const bool disabled = panel.securityPanel && id >= 1 && id <= securities_.size() && securities_[id - 1];
    if (disabled || (panel.cardReader && security &&
                     security->useCardReader(panel.contents, {}) == DoorControl::CardResult::AlreadyDisabled)) {
        player.postMessage(messages::Id::AlreadyDisabled);
        return;
    }
    if (panel.storesItems() && panel.contents == player::emptyPanel &&
        world_->offers(index, player.inventory()).empty()) {
        player.postMessage(messages::Id::EmptyPanel);
        return;
    }
    if (panel.elevator) audio.interfaceMotor();
    player.clearMessages();
    panel_ = index;
    interface_.emplace();
    blink_ = 0;
    interface_->contents=panel.contents;
    interface_->zoneName=interaction::original::codes[zone_].zone;
    interface_->securityPanel=panel.securityPanel;
    interface_->codeReader=panel.codeReader;
    interface_->elevator=panel.elevator;
    interface_->elevatorIndex=panel.contents;
    interface_->elevatorZone=zone_;
    interface_->elevatorSector=unsigned(panel.sector);
    auto phase = interaction::Phase::Opening;
    if (panel.usesCard() || (panel.storesItems() && ignoreLockerCodes)) {
        showContents(player);
        if (!panel.usesCard()) phase = interaction::Phase::PanelSlide;
    } else {
        interface_->screen=interaction::Screen::Code;
        interface_->codeAccepted=authorizedZones_[zone_];
        if(interface_->codeAccepted) interface_->notice="CODE ZONE "+interface_->zoneName+" ALREADY SEIZED";
    }
    startPhase(phase);
    if (interface_->screen != interaction::Screen::Cards) audio.interfaceMotor();
}

void ItemSession::showContents(const SurvivalSession& player)
{
    auto& s=*interface_; s.selection=0; s.notice.clear();
    const auto& panel=world_->panels()[*panel_];
    if (panel.codePanel) s.screen=interaction::Screen::Plan;
    else if (panel.usesCard()) {
        s.screen=interaction::Screen::Cards;
        s.cards=player.inventory().cards();
        // Availability is not compatibility. Show even one incompatible card;
        // the reader rejects its family/identifier only when confirmed.
        if (std::none_of(s.cards.begin(),s.cards.end(),[](int c){return c>=0;}))
            s.notice=panel.elevator?"No elevator card":"No security card";
    } else {
        s.screen = panel.weapon ? interaction::Screen::Weapon : interaction::Screen::Supply;
        refreshInventory(player);
        s.multipleWeapons = player.inventory().multipleWeaponSlots();
        s.offers = world_->offers(*panel_, player.inventory());
        s.offerIndex = 0;
        s.replacing = false;
        s.selection = panel.contents == player::emptyPanel ? 1 : 0;
    }
}
void ItemSession::scroll(bool previous)
{
    using interaction::Screen;
    auto& s = *interface_;
    // Traverse the complete keypad or the (deposit, yes/no) pairs with one wheel.
    const int delta = previous ? -1 : 1;
    if (s.screen == Screen::Code) {
        s.selection = unsigned(std::clamp(int(s.selection) + delta, 0, int(interaction::keypadExit)));
    } else if (s.screen == Screen::Supply || s.screen == Screen::Weapon) {
        const int count = s.contents == player::emptyPanel ? int(s.offers.size()) : 1;
        if (!count) return;
        const int choice = std::clamp(int(2 * s.offerIndex + s.selection) + delta, 0, 2 * count - 1);
        s.offerIndex = unsigned(choice / 2);
        s.selection = unsigned(choice % 2);
    } else {
        navigate(previous ? Action::Up : Action::Down);
    }
    blink_ = 0;
    s.blinkVisible = true;
}

void ItemSession::navigate(Action action)
{
    auto& s=*interface_;
    if (action == Action::Previous || action == Action::Next) {
        scroll(action == Action::Previous);
        return;
    }
    const bool horizontal=action==Action::Left || action==Action::Right;
    if ((s.screen == interaction::Screen::Supply || s.screen == interaction::Screen::Weapon) &&
        s.contents == player::emptyPanel && !horizontal && !s.offers.empty()) {
        const int delta = action == Action::Up ? -1 : 1;
        s.offerIndex = unsigned(std::clamp(int(s.offerIndex) + delta, 0, int(s.offers.size()) - 1));
        s.selection = 1; // Changing the item never carries a previous Yes.
        blink_ = 0;
        s.blinkVisible = true;
        return;
    }
    if (s.screen==interaction::Screen::Elevator) {
        if (!horizontal) s.selection=unsigned(std::clamp(int(s.selection)+(action==Action::Up?1:-1),0,3));
        s.notice.clear(); return;
    }
    if (s.screen==interaction::Screen::Inventory) {
        if (horizontal) return;
        const int delta=action==Action::Up?-1:1;
        if (s.inventoryUse) {
            const int last = int(s.lastInventoryAction());
            s.useSelection=unsigned(std::clamp(int(s.useSelection)+delta,0,last));
        }
        else s.selection=unsigned(std::clamp(int(s.selection)+delta,0,5));
        blink_=0; s.blinkVisible=true; return;
    }
    if ((s.screen==interaction::Screen::Cards || s.screen==interaction::Screen::Codes) && horizontal) return;
    if ((s.screen==interaction::Screen::Supply || s.screen==interaction::Screen::Weapon) &&
        !horizontal && !s.replacing) return;
    if (s.screen!=interaction::Screen::Codes) s.notice.clear();
    const int delta=(action==Action::Left || action==Action::Up)?-1:1;
    if (s.screen==interaction::Screen::Code) {
        constexpr int columns = interaction::keypadColumns;
        const int row = int(s.selection) / columns;
        const int col = int(s.selection) % columns;
        if (s.selection == interaction::keypadExit) {
            if (action == Action::Up) s.selection = interaction::keypadColumns;
        } else if (row == 1 && action == Action::Down) {
            s.selection = interaction::keypadExit;
        } else if (horizontal) {
            s.selection = unsigned(row * columns + std::clamp(col + delta, 0, columns - 1));
        } else {
            s.selection = unsigned(std::clamp(row + delta, 0, 1) * columns + col);
        }
    } else if (s.screen==interaction::Screen::Cards) {
        unsigned count=unsigned(std::count_if(s.cards.begin(),s.cards.end(),[](int c){return c>=0;}));
        s.selection=unsigned(std::clamp(int(s.selection)+delta,0,int(count)));
    } else s.selection=unsigned(std::clamp(int(s.selection)+delta,0,1));
    blink_=0; s.blinkVisible=true;
}
void ItemSession::confirmCode()
{
    auto& s=*interface_;
    s.pressedKey=s.selection; s.fingerPhase=1;
    if (s.selection == interaction::keypadErase) {
        if (!s.entered.empty()) s.entered.pop_back();
        return;
    }
    if (s.selection != interaction::keypadEnter) {
        if (s.entered.size() < 6)
            s.entered += char('A' + s.selection - (s.selection > interaction::keypadErase ? 1 : 0));
        return;
    }
    const auto checksum=interaction::codeChecksum(s.entered);
    if (!checksum) return;
    if (!accessCode_) { s.notice="CODE DATA UNAVAILABLE"; return; }
    s.codeAccepted=*checksum==*accessCode_;
    s.notice=s.codeAccepted?"OK...":"WRONG CODE!!...";
    startPhase(interaction::Phase::CodeResult);
}
void ItemSession::confirmCard(SurvivalSession& player, GameAudio& audio)
{
    auto& s=*interface_;
    unsigned index=0;
    std::optional<std::uint16_t> card;
    for (int value:s.cards) if (value>=0) {
        if (index++==s.selection) card=std::uint16_t(value);
    }
    if (!card) { if (s.elevator) audio.interfaceMotor(); interface_.reset(); return; } // Original Exit entry.
    if (s.replacing) {
        if (s.selection >= s.offers.size()) return;
        const auto result = world_->commit(*panel_, player.inventory(), s.offers[s.selection]);
        if (result == player::Transfer::Exchanged) {
            s.screen = interaction::Screen::Supply;
            s.contentTaken = true;
            closePanel(audio);
        } else {
            showContents(player);
        }
        return;
    }
    if (s.elevator) {
        if ((*card&0xf000)!=0) { s.notice="Incompatible card type"; return; }
        audio.interfaceMotor();
        s.screen=interaction::Screen::Elevator; s.selection=0;
        s.useSelection=*card&0xff; s.notice.clear(); pendingCard_=card;
        startPhase(interaction::Phase::Opening); return;
    }
    if ((*card&0xf000)!=(s.securityPanel?0x2000:0x1000)) { s.notice="Incompatible card type"; return; }
    pendingCard_=card;
    s.screen=interaction::Screen::Reader; s.notice.clear();
    startPhase(interaction::Phase::Opening);
    audio.interfaceMotor();
}
void ItemSession::usePendingCard(SurvivalSession& player, GameAudio& audio, DoorControl* security)
{
    auto& s=*interface_;
    if (!pendingCard_) return;
    if (s.codeReader) {
        if ((*pendingCard_&0xff)!=(s.contents&0xff)) {
            s.screen=interaction::Screen::Reader; s.notice="CARD REFUSED...";
        } else {
            audio.acceptCard(); s.cardAccepted=true;
            s.notice="CARD ACCEPTED...."; s.selection=0; s.codeIndex=0;
        }
        return;
    }
    if (s.securityPanel) {
        const unsigned id=s.contents&0xff;
        // EXE 0x95e4: global byte[0x60a7 + id - 1]; never touches a door.
        s.cardAccepted=id>=1 && id<=securities_.size() &&
            (*pendingCard_&0xff)==(s.contents>>8);
        if (s.cardAccepted) {
            if(!securities_[id-1]) ++completedSecurities_;
            securities_[id-1]=true; audio.acceptCard();
            if(zone_==21 && completedSecurities_==16) selfDestruction_.activate();
            s.notice="SECURITY "+std::to_string(id)+" DEACTIVATED..";
        } else s.notice="IMPOSSIBLE TO DEACTIVATE THE SECURITY";
        return;
    }
    if (!security) { interface_.reset(); return; }
    const auto result=security->useCardReader(s.contents,pendingCard_);
    using Result=DoorControl::CardResult;
    auto message = messages::Id::CardRejected;
    if (result == Result::Unlocked) {
        audio.acceptCard();
        message = messages::Id::DoorUnlocked;
    } else if (result == Result::AlreadyDisabled) {
        message = messages::Id::AlreadyDisabled;
    }
    player.postMessage(message);
    s.screen = interaction::Screen::Reader;
    s.notice = messages::text(message);
}

void ItemSession::showCode()
{
    auto& s=*interface_;
    s.codeZone.reset();
    if (s.codeIndex>=codeTargets_.size()) { s.notice="CODE DATA UNAVAILABLE"; return; }
    const auto index=codeTargets_[s.codeIndex];
    if (index>=interaction::original::codes.size()) { s.notice="CODE DATA UNAVAILABLE"; return; }
    s.codeZone = index;
    const auto& code=interaction::original::codes[index];
    s.notice="CODE ZONE "+std::string(code.zone)+"  "+std::string(code.letters);
}
void ItemSession::confirmElevator(GameAudio& audio)
{
    const auto& s = *interface_;
    const auto* route = interaction::original::route(s.elevatorIndex, s.selection);
    if (!route || !interaction::original::admitted(*route, s.useSelection, s.elevatorZone, s.elevatorSector))
        return;

    const auto& lift = interaction::original::lifts[s.elevatorIndex];
    if (route->zone != s.elevatorZone || route->sector != s.elevatorSector) {
        const auto source = std::find_if(lift.routes.begin(), lift.routes.end(), [&](const auto& r) {
            return r.exists && r.zone == s.elevatorZone && r.sector == s.elevatorSector;
        });
        if (source == lift.routes.end()) return; // No known departure floor.
        travel_ = Travel{route->zone, {route->sector, lift.x, lift.y, lift.angle},
                         ElevatorTravel{s.elevatorIndex, source->floor, route->floor}};
    }
    audio.interfaceKey();
    interface_.reset();
    clearInput();
}

void ItemSession::confirm(SurvivalSession& player, GameAudio& audio, const Camera& camera)
{
    using interaction::Screen;
    switch (interface_->screen) {
    case Screen::Elevator: confirmElevator(audio); return;
    case Screen::Inventory:
        audio.interfaceKey();
        if (interface_->selection==5 || (interface_->selection==0 && interface_->inventoryUse))
            audio.interfaceMotor();
        confirmInventory(player, camera); return;
    case Screen::Codes:
        audio.interfaceKey();
        if (interface_->selection) { interface_->screen=Screen::Reader; interface_->notice.clear(); startPhase(interaction::Phase::CardWithdraw); }
        else if (!codeTargets_.empty()) {
            interface_->codeIndex=(interface_->codeIndex+1)%codeTargets_.size(); showCode();
        }
        return;
    case Screen::Code:
        if (interface_->selection==interaction::keypadExit) closePanel(audio);
        else { audio.interfaceKey(); confirmCode(); }
        return;
    case Screen::Cards: audio.interfaceKey(); confirmCard(player, audio); return;
    case Screen::Reader: startPhase(interaction::Phase::CardWithdraw); return;
    case Screen::Plan: return;
    case Screen::Supply:
    case Screen::Weapon: confirmContents(player, audio); return;
    }
}

void ItemSession::confirmContents(SurvivalSession& player, GameAudio& audio)
{
    using interaction::Screen;
    using player::Transfer;
    audio.confirmItemSelection();
    auto& s = *interface_;
    if (s.selection || s.offerIndex >= s.offers.size()) {
        closePanel(audio);
        return;
    }
    const auto& offer = s.offers[s.offerIndex];
    if (offer.result == Transfer::LiftCardRequired) return;
    if (offer.requiresChoice() && !s.replacing) {
        s.replacing = true;
        // A smaller or equal bottle requires deliberate selection, including
        // when both percentages floor to the same value.
        s.selection = offer.incoming < offer.outgoing ||
            (offer.incoming == offer.outgoing && offer.incomingRemainder <= offer.outgoingRemainder);
        s.blinkVisible = true;
        blink_ = 0;
        return;
    }
    if (offer.result == Transfer::Exchanged && s.offers.size() > 1) {
        s.screen = Screen::Cards;
        s.replacing = true;
        s.blinkVisible = true;
        blink_ = 0;
        return;
    }
    const auto result = world_->commit(*panel_, player.inventory(), offer);
    if (result == Transfer::Taken || result == Transfer::Exchanged || result == Transfer::Deposited) {
        s.contentTaken = result != Transfer::Deposited;
        closePanel(audio);
    } else if (result == Transfer::Capacity) {
        if (s.screen == Screen::Supply)
            s.notice = (s.contents >> 12) == 6 ? "ALREADY HAVE A MINE" : "ALREADY HAVE TWO INJECTORS";
    } else {
        // A pause-menu mode change can invalidate the displayed terms.
        showContents(player);
    }
}

void ItemSession::update(const Camera* camera, bool active, const collision::World& obstacles,
                         SurvivalSession& player, GameAudio& audio, DoorControl* security, double seconds,
                         bool enemyInConnectedSet, bool ignoreLockerCodes)
{
    const bool inventory=std::exchange(inventoryRequested_,false);
    const bool take=std::exchange(take_,false), injector=std::exchange(injector_,false);
    const bool oxygen=std::exchange(oxygen_,false);
    const auto action=std::exchange(action_,Action::None);
    if (!player.alive()) { interface_.reset(); return; }
    if (modal() && action==Action::Cancel) {
        if (interface_->screen==interaction::Screen::Inventory || interface_->elevator) audio.interfaceMotor();
        interface_.reset(); return;
    }
    if (!camera || !active) { resumeAnimation_=true; return; }
    if (resumeAnimation_) { seconds=0; resumeAnimation_=false; }
    if (modal()) {
        if (interface_->pressedKey && ++interface_->fingerPhase>3) {
            interface_->pressedKey.reset(); interface_->fingerPhase=0;
        }
        if (interface_->screen == interaction::Screen::Weapon &&
            interface_->multipleWeapons != player.inventory().multipleWeaponSlots() &&
            interface_->phase != interaction::Phase::Closing && !interaction::isMovie(interface_->phase)) {
            showContents(player);
            if (interface_->offers.empty()) {
                interface_.reset();
                player.postMessage(messages::Id::EmptyPanel);
            }
            return; // A mode change in the pause menu invalidates the previous terms.
        }
        if (animate(seconds,player,audio,security)) return;
        interface_->blinkVisible=(blink_++%64)<32; // Original selector counter, not a recovered Hz rate.
        if (action==Action::Confirm) confirm(player, audio, *camera);
        else if (action!=Action::None) {
            const auto before=interface_->selection;
            navigate(action);
            if (interface_->screen==interaction::Screen::Cards && interface_->selection!=before)
                audio.interfaceKey();
        }
        return;
    }
    if (inventory && available_) {
        if (enemyInConnectedSet) {
            player.postMessage(messages::Id::MapBlocked);
            return;
        }
        player.clearMessages(); // EXE 0x6f17 clears the queue before inventory mode 0.
        panel_.reset(); interface_.emplace(); blink_=0;
        interface_->screen=interaction::Screen::Inventory;
        refreshInventory(player); audio.interfaceMotor(); return;
    }
    if (take) {
        const auto target=world_?world_->target(*camera,obstacles):std::nullopt;
        if (target) open(*target, player, audio, security, ignoreLockerCodes);
        return; // One E selects one context; opening never confirms or also uses a door.
    }
    // Only the first successful shortcut in this pump can own the movie.
    if (injector && useConsumable(player, interaction::Consumable::Injector)) return;
    if (oxygen) useConsumable(player, interaction::Consumable::Oxygen);
}

bool ItemSession::useConsumable(SurvivalSession& player, interaction::Consumable item, std::optional<unsigned> slot)
{
    auto& inventory = player.inventory();
    auto& vitals = player.vitals();
    bool used = false;
    if (item == interaction::Consumable::Oxygen) {
        used = inventory.useOxygen(vitals);
    } else {
        used = slot ? inventory.useInjector(vitals, *slot) : inventory.useInjector(vitals);
    }
    if (!used || !available_) return used;

    // Commit once above. Playback has no access to the pre-use vitals or loadout.
    quickUse_ = !interface_;
    if (quickUse_) {
        interface_.emplace();
        interface_->screen = interaction::Screen::Inventory;
    }
    interface_->consumable = item;
    startPhase(interaction::Phase::Movie);
    return true;
}

void ItemSession::refreshInventory(const SurvivalSession& player)
{
    auto& s=*interface_;
    s.fullHealth = player.vitals().health() == player::Vitals::maximumHealth;
    s.activeOxygen = player.vitals().oxygen();
    s.oxygenUsable = player.inventory().canUseOxygen(player.vitals());
    s.cards=player.inventory().cards(); s.injectors=player.inventory().injectors();
    s.oxygenReserve=player.inventory().oxygenReserve(); s.mine=player.inventory().mine();
    s.batteryCharge=player.inventory().batteryCharge(); s.batteryMode=player.inventory().batteryMode();
}
void ItemSession::confirmInventory(SurvivalSession& player, const Camera& camera)
{
    auto& s=*interface_;
    if (s.selection==5) { interface_.reset(); return; }
    if (s.inventoryUse) {
        if (s.selection == 4 && !s.useSelection && camera.sector && *camera.sector < sectorCount_ &&
            player.inventory().useMine()) {
            bombPlacement_=true;
            interface_.reset();
            return;
        }
        if (s.selection==0) {
            using Mode=player::BatteryMode;
            if (s.useSelection==0)
                player.inventory().setBatteryMode(s.batteryMode==Mode::Off ? Mode::Radar : Mode::Off);
            else if (s.useSelection==1)
                player.inventory().setBatteryMode(s.batteryMode==Mode::Optics ? Mode::Radar : Mode::Optics);
            interface_.reset();
            return;
        } else if (s.selection==2 && s.injectors[0]>0 && s.injectors[1]>0) {
            if (s.useSelection<2) useConsumable(player, interaction::Consumable::Injector, s.useSelection);
        } else if (!s.useSelection) {
            if (s.selection==1) useConsumable(player, interaction::Consumable::Oxygen);
            else if (s.selection==2) useConsumable(player, interaction::Consumable::Injector);
        }
        s.inventoryUse=false; refreshInventory(player); return;
    }
    if ((s.selection==4 && s.mine>=0) || (s.selection==0 && s.batteryCharge>0) ||
        (s.selection==1 && player.inventory().canUseOxygen(player.vitals())) ||
        (s.selection==2 && player.inventory().canUseInjector(player.vitals()))) {
        s.inventoryUse=true; s.useSelection=0;
    }
}

unsigned ItemSession::completedSecurities() const
{
    return completedSecurities_;
}

void ItemSession::finishEvacuation()
{
    completedSecurities_=0;
    selfDestruction_.deactivate();
}

const SelfDestruction& ItemSession::selfDestruction() const
{
    return selfDestruction_;
}

bool ItemSession::busy() const
{
    return modal() || inventoryRequested_ || take_;
}
