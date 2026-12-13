#include "test_check.h"
#include "extremis/gameplay/player/self_destruction.h"
#include "extremis/resources/game_lab.h"
#include "extremis/world/door.h"
#include "extremis/world/door_control.h"
#include "extremis/world/player_collision.h"
#include "extremis/ui/game_messages.h"

#include <chrono>
#include <exception>
#include <iostream>
#include <vector>

namespace {
using extremis_test::check;

void pauseAndResume()
{
    using std::chrono::seconds;
    SelfDestruction countdown;
    check(!countdown.update(65535,false) && countdown.remaining()==48000,"Inactive counter changed");
    check(!countdown.update(65535,true) && !countdown.active(),"Unarmed update activated event");
    countdown.activate();
    const collision::World world;
    const std::vector<doors::Door> doors;
    game_lab::Level level;
    const DoorControl::Time origin{};
    DoorControl control(world,doors,level,origin);
    check(!control.beginFrame(true,origin),"Entry not discarded");
    check(control.beginFrame(true,origin + seconds{1}),"Active frame missing");
    const auto ticks = control.gameplayTicks(origin + seconds{1});
    check(ticks==161,"Did not read original PIT word including reset-to-one");
    countdown.update(ticks,true);
    control.resetCounter(origin + seconds{1});
    check(countdown.remaining()==47839,"Subtraction used seconds/phase instead of word");
    countdown.activate();
    check(countdown.remaining()==47839,"Repeated activation reset time");
    control.beginFrame(false,origin + seconds{2});
    countdown.update(control.gameplayTicks(origin + seconds{50}),false);
    check(countdown.remaining()==47839,"Paused clock charged destruction time");
    check(!control.beginFrame(true,origin + seconds{100}),"Resume must discard inactive time");
    control.resetCounter(origin + seconds{100});
    check(control.beginFrame(true,origin + seconds{101}),"Resume failed");
    countdown.update(control.gameplayTicks(origin + seconds{101}),true);
    check(countdown.remaining()==47678,"Resume caught up paused interval");
}

void expiry()
{
    SelfDestruction overflow;
    overflow.activate();
    check(overflow.update(65535, true) && overflow.remaining() == 0, "Unsigned word not zero-extended");
    check(!overflow.update(1, true), "Second expiry notification");
}

void messageLifetime()
{
    messages::Queue queue;
    queue.postDestruction(48000);
    check(queue.visible()[0]=="ATTENTION:\r\n5M 00S UNTIL EXPLOSION!","Initial display");
    queue.postDestruction(47999);
    const auto visible = queue.visible();
    check(visible[0] == "ATTENTION:\r\n4M 59S UNTIL EXPLOSION!" && visible[1].empty(),
          "Formatting or duplicate entries");
    auto copy = queue;
    queue.clear();
    check(!copy.visible()[0].empty(),"Message storage not owned");
    copy.postDestruction(159);
    check(copy.visible()[0]=="ATTENTION:\r\n0M 00S UNTIL EXPLOSION!","Truncation below one second");
    copy.update(60,false);
    check(!copy.visible()[0].empty(),"Pause expired message");
    copy.update(5,true);
    check(copy.visible()[0].empty(),"Original message lifetime lost");
}
} // namespace

int main()
{
    try {
        pauseAndResume();
        expiry();
        messageLifetime();
        std::cout<<"Self-destruction PIT, pause/resume, expiry and message tests passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
