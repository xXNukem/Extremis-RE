#include "extremis/world/original_travel.h"

namespace interaction::original {

const Route* route(unsigned lift, unsigned row)
{
    if (lift >= lifts.size()) return nullptr;
    const auto& routes = lifts[lift].routes;
    // The displayed rows run in reverse order through the four native records.
    return row < routes.size() ? &routes[routes.size() - 1 - row] : nullptr;
}
bool admitted(const Route& r, unsigned card, unsigned zone, unsigned sector)
{
    constexpr unsigned masterCard = permissions.size() + 1;
    if (!r.exists || card < 1 || card > masterCard) return false;
    if (card == masterCard || (r.zone == zone && r.sector == sector)) return true;
    const auto& p=permissions[card-1];
    for (unsigned i=0;i<p.count;++i)
        if (p.destinations[i].zone==r.zone && p.destinations[i].sector==r.sector) return true;
    return false;
}

} // namespace interaction::original
