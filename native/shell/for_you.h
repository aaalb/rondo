// Home's own sections, from what this Y1 plays (YouTube Music signed out keeps no history, and its
// home is the same for everyone): the streamed songs heard lately, a radio from the last song heard,
// the latest albums and singles of the artists played most, and their top songs not on the card.
// The answers are kept 3 hours (the requests' cache), so Home opens at once after the first time.
#pragma once
#include <functional>
#include <vector>

#include "../core/api.h"
#include "../services/core.h"

namespace rondo::shell {

// a streamed song heard through (playStatsTick): first in Recently played (kept in a file by the prefs)
void noteStreamPlayed(const Item& song);
// the sections, asked through `requests` (cancelled with them): done() once, with those it could build,
// in Home's order (Recently played, Radio, New from your artists, More from <artist>…)
void forYouSections(Requests& requests, std::function<void(std::vector<Section>)> done);

}  // namespace rondo::shell
