#pragma once

#include <string>

namespace campaign_names {

// The UI uses the campaign's zero-based zone, never the physical lift floor.
std::string level(unsigned zone);

// The supply panel has room for two lines. The pocket shows both on one row.
struct CardLabel {
    std::string primary;
    std::string secondary;
    std::string row() const;
};
CardLabel card(int packed);

} // namespace campaign_names
