#include "shuffle_skip.h"

#include <stdio.h>
#include <time.h>

#include <algorithm>
#include <random>
#include <set>

#include "app.h"

namespace rondo::shell {
namespace {

std::set<std::string> g_skip;

std::string file() { return g_prefsPath.substr(0, g_prefsPath.rfind('/') + 1) + "shuffle-skip.txt"; }

void toPlayer() {
  std::vector<std::string> v(g_skip.begin(), g_skip.end());
  g_player.shuffleSkip(v);
}

void save() {
  std::string tmp = file() + ".tmp";
  FILE* f = fopen(tmp.c_str(), "wb");
  if (!f) return;
  for (const std::string& p : g_skip) fprintf(f, "%s\n", p.c_str());
  bool ok = fclose(f) == 0;
  if (ok) rename(tmp.c_str(), file().c_str());
}

}  // namespace

bool shuffleSkips(const std::string& path) { return g_skip.count(path) != 0; }

void setShuffleSkip(const std::string& path, bool skip) {
  if (skip) g_skip.insert(path);
  else g_skip.erase(path);
  save();
  toPlayer();
}

void shuffleSkipLoad() {
  g_skip.clear();
  if (FILE* f = fopen(file().c_str(), "rb")) {
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
      std::string s(line);
      while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
      if (!s.empty()) g_skip.insert(s);
    }
    fclose(f);
  }
  toPlayer();
}

void shuffleForPlay(std::vector<std::string>& paths) {
  static std::mt19937 rng(uint32_t(time(nullptr)));
  std::vector<std::string> kept;
  for (const std::string& p : paths)
    if (!g_skip.count(p)) kept.push_back(p);
  if (!kept.empty()) paths.swap(kept);
  std::shuffle(paths.begin(), paths.end(), rng);
}

}  // namespace rondo::shell
