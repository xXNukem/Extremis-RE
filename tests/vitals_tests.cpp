#include "test_check.h"
#include "extremis/gameplay/player/player_vitals.h"

#include <climits>
#include <exception>
#include <iostream>
#include <limits>

namespace {
using extremis_test::check;

void initialAndDamage()
{
    player::Vitals state;
    check(state.health() == 1000 && state.oxygen() == 288000 && state.alive(),
          "New-game template differs from EXE");
    state.applyDamage(2); // Subtraction in original 0x1663f..0x16657.
    check(state.health() == 998 && state.oxygen() == 288000,"Damage changed wrong resource");
    for (const int invalid : {-1, INT_MIN, 0}) state.applyDamage(invalid);
    check(state.health() == 998,"Invalid damage healed player or overflowed");
    state.restoreHealth();
    check(state.health() == 1000,"Injector did not restore full health");
    state.applyDamage(INT_MAX);
    check(state.health() == 0 && !state.alive() &&
          state.deathCause() == player::DeathCause::Health,"Lethal damage not latched");
    state.update(100, true);
    state.restoreHealth();
    int reserve = 288000;
    check(!state.exchangeOxygen(reserve) && state.oxygen() == 288000 && state.health() == 0,
          "Dead player updated, recovered or consumed a reserve");
    state.reset();
    check(state.health() == 1000 && state.oxygen() == 288000 && state.alive(),"Reset retained death state");
}

void suitFlashes()
{
    for (const int fps : {18,30,60,144}) {
        player::Vitals state;
        state.applyDamage(2, 1u << 5);
        for (int i = 0; i < fps; ++i) {
            state.update(1.0 / fps, true);
            const int tick = (i + 1) * 18 / fps;
            check(state.suitFlashes() == ((tick & 4) ? 32u : 0u), "Suit blink depends on FPS");
        }
        state.update(2.0 / 18, true);
        state.applyDamage(2, 1u << 2);
        state.applyDamage(0);
        state.update(300, false);
        check(state.suitFlashes() == 36, "Pause or rejected damage changed overlapping suit flashes");
        state.update(24.0 / 18, true);
        check(state.suitFlashes() == 36, "First flash expired early");
        state.update(8.0 / 18, true);
        check(state.suitFlashes() == 4, "A later hit extended the previous flash");
        state.update(24.0 / 18, true);
        check(!state.suitFlashes() && state.health() == 996, "Expired flashes affected vitals");
    }

    player::Vitals state;
    state.update(4.0 / 18, true);
    state.applyDamage(250);
    check(state.suitFlashes() == 63, "Unspecified damage selected a body part");
    state.update(49.0 / 18, true);
    check(state.suitFlashes() == 63, "Suit missed the final lit tick");
    state.update(1.0 / 18, true);
    check(!state.suitFlashes(), "Suit kept flashing beyond 50 ticks");
    state.applyDamage(2);
    state.restoreHealth();
    state.applyDamage(2, 1);
    check(state.suitFlashes() == 1, "Healing left old flashes on the next hit");
    state.clearSuitFlashes();
    check(!state.suitFlashes() && state.health() == 998, "Clearing the visor changed health");
    state.applyDamage(2);
    state.startWith(500, 72000);
    state.update(4.0 / 18, true);
    check(!state.suitFlashes(), "Checkpoint inherited suit damage from a previous game");
    state.applyDamage(500);
    check(!state.suitFlashes(), "Death retained suit flashes");
    state.reset();
    state.update(4.0 / 18, true);
    check(!state.suitFlashes(), "New game retained suit flashes");
}

void clockAndPause()
{
    for (int fps : {1,18,30,60,144,240}) {
        player::Vitals state;
        for (int i = 0; i < 60*fps; ++i) state.update(1.0/fps,true);
        check(state.oxygen() == 288000-9600 && state.health() == 1000,
              "Nominal 160 Hz consumption depends on rendering FPS");
    }
    player::Vitals state;
    state.update(0.5/160,true);
    state.update(1800,false);
    check(state.oxygen() == 288000,"Paused simulation consumed oxygen");
    state.update(0.5/160,true);
    check(state.oxygen() == 287999,"Pause lost fractional active tick");
    for (double invalid : {0., -1., std::numeric_limits<double>::quiet_NaN(),
                           std::numeric_limits<double>::infinity()}) state.update(invalid,true);
    check(state.oxygen() == 287999,"Invalid time consumed oxygen");
    player::Vitals increased;
    increased.update(60,true,true);
    check(increased.oxygen() == 288000-19200,"Original modifier did not double use");
}

void largeReserve()
{
    player::Vitals state;
    state.startWith(900, INT_MAX);
    state.update(0.5 / 160, true, true);
    check(state.oxygen() == INT_MAX && state.alive(), "Large reserve consumed early");
    // Together the two calls consume ceil(INT_MAX / 2) ticks. The second
    // duration alone is still below the immediate depletion threshold.
    state.update((double(INT_MAX) * 0.5) / 160, true, true);
    check(state.oxygen() == 0 && state.deathCause() == player::DeathCause::Oxygen,
          "Double consumption failed on the last odd unit");
}

void depletionAndExchange()
{
    player::Vitals state;
    state.update(60,true);
    int bottle = 144000;
    check(state.exchangeOxygen(bottle) && state.oxygen() == 144000 && bottle == 278400,
          "Bottle was added instead of exchanged");
    bottle = -1;
    check(!state.exchangeOxygen(bottle) && state.oxygen() == 144000,"Absent reserve accepted");
    bottle = INT_MAX;
    check(state.exchangeOxygen(bottle) && state.oxygen() == 288000 && bottle == 144000,
          "Oxygen maximum not bounded");
    state.update(1799,true);
    check(state.alive() && state.oxygen() == 160,"Oxygen reached zero early");
    state.update(1,true);
    check(!state.alive() && state.oxygen() == 0 && state.health() == 1000 &&
          state.deathCause() == player::DeathCause::Oxygen,"Oxygen death altered health/cause");
    state.update(1e300, true);
    state.applyDamage(1000);
    check(state.health() == 1000 && state.deathCause() == player::DeathCause::Oxygen,
          "Death cause/state changed after death");
    state.reset();
    state.update(1e300,true);
    check(state.oxygen() == 0,"Long active interval overflowed");
    state.reset();
    bottle = 0;
    state.exchangeOxygen(bottle);
    check(!state.alive() && bottle == 288000,"Empty bottle exchange failed to reach zero");
}
} // namespace

int main()
{
    try {
        initialAndDamage();
        suitFlashes();
        clockAndPause();
        depletionAndExchange();
        largeReserve();
        std::cout << "Original vitals template, clock, damage, recovery and death passed.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
