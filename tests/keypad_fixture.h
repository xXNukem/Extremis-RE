#pragma once

#include "app/session/item_session.h"
#include "extremis/ui/original_interactions.h"
#include "test_check.h"

#include <SDL3/SDL_scancode.h>

#include <string_view>

namespace extremis_test {
// The caller controls event delivery and timing, including the final confirmation.
// Leave the cursor on Enter so tests can submit, inspect feedback or cancel.
template<class Press>
void enterLetters(const ItemSession& items, std::string_view value, SDL_Scancode confirm, Press press)
{
    const auto select = [&](unsigned key) {
        // Two seven-key rows. Reach the row before moving along it.
        constexpr unsigned columns = 7;
        for (unsigned move = 0; move <= columns; ++move) {
            const auto* state = items.interfaceState();
            check(state && state->screen == interaction::Screen::Code, "Lost keypad during selection");
            const auto current = state->selection;
            if (current == key) return;
            check(move < columns, "Keypad failed to reach selected key");
            if (current / columns != key / columns)
                press(current > key ? SDL_SCANCODE_UP : SDL_SCANCODE_DOWN);
            else
                press(current > key ? SDL_SCANCODE_LEFT : SDL_SCANCODE_RIGHT);
        }
    };
    for (const char c : value) {
        // Erase occupies the last cell of the first row, between F and G.
        check(c >= 'A' && c <= 'L', "Unexpected keypad letter");
        select(static_cast<unsigned>(c - 'A') + (c >= 'G' ? 1u : 0u));
        press(confirm);
    }
    select(13);
}
} // namespace extremis_test
