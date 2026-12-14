// Songs left out when shuffling (an album's skits, its intro): marked from a song's menu, kept in
// shuffle-skip.txt beside the settings, one path a line. Shuffle in the player and the Shuffle rows
// pass them by; played in order, or chosen, they play as any other.
#pragma once
#include <string>
#include <vector>

namespace rondo::shell {

bool shuffleSkips(const std::string& path);
void setShuffleSkip(const std::string& path, bool skip);
// the list read and handed to the player (at start)
void shuffleSkipLoad();
// paths shuffled for a Shuffle row, the songs it skips left out (unless that leaves none)
void shuffleForPlay(std::vector<std::string>& paths);

}  // namespace rondo::shell
