// The main menu's Games: the Java ME games (.jar files) in the Games folder of the card and of the
// internal storage, each under the name and with the icon its own manifest gives it. Rondo ships no game
// and no picture of one: everything here is read from the owner's files when the screen opens.
//
// Reading the zips and writing the icons run on a thread of their own, and the rows are made when it is
// done. An icon is a PNG inside the jar; it is copied once into the data folder and then shown like any
// picture on the card, so the helper process decodes it and the drawing process only uploads the result.
#include <dirent.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <memory>
#include <set>
#include <thread>

#include "../core/fold.h"
#include "../core/jar.h"
#include "app.h"
#include "main_queue.h"
#include "screens.h"

namespace rondo::shell {

namespace {

struct Game {
  Midlet midlet;
  std::string icon;  // the copy of its icon in the data folder ("" none)
};

constexpr size_t kMaxIcon = 256 << 10;

bool isJar(const char* name) {
  size_t n = strlen(name);
  return name[0] != '.' && n > 4 && !strcasecmp(name + n - 4, ".jar");  // ".": the "._x.jar" a Mac leaves on a card
}

// the jars in a folder and in the folders just inside it (a game's own folder)
void collect(const std::string& dir, int depth, std::vector<std::string>& out) {
  DIR* d = opendir(dir.c_str());
  if (!d) return;
  std::vector<std::string> inside;
  while (dirent* e = readdir(d)) {
    if (e->d_name[0] == '.' || out.size() >= 300) continue;
    std::string p = dir + "/" + e->d_name;
    struct stat st;
    if (stat(p.c_str(), &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) {
      if (depth < 1) inside.push_back(p);
    } else if (S_ISREG(st.st_mode) && isJar(e->d_name)) {
      out.push_back(p);
    }
  }
  closedir(d);
  for (const std::string& p : inside) collect(p, depth + 1, out);
}

// FNV-1a over what makes a jar's icon this one: another game, or the same file changed, gets a new copy
std::string iconName(const std::string& jar, const struct stat& st, const Midlet& m) {
  uint64_t h = 1469598103934665603ULL;
  // (the "2": icons copied before the picture cache kept transparency are made again)
  std::string key = "2\n" + jar + "\n" + std::to_string(int64_t(st.st_size)) + "\n" + std::to_string(int64_t(st.st_mtime)) + "\n" + m.icon;
  for (unsigned char c : key) h = (h ^ c) * 1099511628211ULL;
  char buf[24];
  snprintf(buf, sizeof(buf), "%016llx.png", (unsigned long long)h);
  return buf;
}

// The icon inside the jar copied to dir/name (a PNG: that is what a manifest names), written whole to a
// .part and renamed; one already there is kept. "" when the jar has none or it isn't a PNG.
std::string copyIcon(Zip& zip, const std::string& icon, const std::string& dir, const std::string& name) {
  std::string path = dir + name;
  struct stat have;
  if (stat(path.c_str(), &have) == 0 && have.st_size > 0) return path;
  std::string part = path + ".part";
  int fd = open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  bool first = true, ok = fd >= 0;
  if (ok)
    ok = zip.extract(icon, kMaxIcon, [&](const uint8_t* p, size_t n) {
      if (first && (n < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8) != 0)) return false;  // not a picture Rondo can show
      first = false;
      return write(fd, p, n) == ssize_t(n);
    });
  if (fd >= 0) close(fd);
  if (ok && !first && rename(part.c_str(), path.c_str()) == 0) return path;
  unlink(part.c_str());
  return "";
}

std::vector<Game> find(const std::string& iconDir) {
  mkdir(iconDir.c_str(), 0700);
  std::vector<std::string> jars;
  for (const char* root : {"/storage/sdcard0", "/storage/sdcard1"}) collect(std::string(root) + "/Games", 0, jars);
  std::vector<Game> games;
  std::set<std::string> kept;
  for (const std::string& jar : jars) {
    struct stat st;
    Zip zip;
    std::vector<Midlet> midlets;
    if (stat(jar.c_str(), &st) != 0 || !zip.open(jar) || !readMidlets(zip, jar, midlets)) continue;
    for (Midlet& m : midlets) {
      Game g;
      if (!m.icon.empty()) {
        std::string name = iconName(jar, st, m);
        kept.insert(name);
        g.icon = copyIcon(zip, m.icon, iconDir, name);
      }
      g.midlet = std::move(m);
      games.push_back(std::move(g));
    }
  }
  // the icons of games no longer there go
  if (DIR* d = opendir(iconDir.c_str())) {
    while (dirent* e = readdir(d))
      if (e->d_name[0] != '.' && !kept.count(e->d_name)) unlink((iconDir + e->d_name).c_str());
    closedir(d);
  }
  std::stable_sort(games.begin(), games.end(), [](const Game& a, const Game& b) {
    std::string x = fold(a.midlet.name), y = fold(b.midlet.name);  // "Árbol" among the A's
    return x != y ? x < y : a.midlet.jar < b.midlet.jar;
  });
  return games;
}

class GamesScreen : public ShellListScreen {
 public:
  GamesScreen() : ShellListScreen(tr("menu.games")) {
    list_.setMessage(tr("games.looking"));
    // The scan starts once the screen has slid in (250 ms) and runs at SCHED_IDLE: memory work on a thread
    // of this process during the slide cost a refresh in 3 of 10 openings with 60 games on the card
    // (docs/device/native.md, "Keeping frames on time").
    std::string dir = g_prefsPath.substr(0, g_prefsPath.rfind('/') + 1) + "game-icons/";
    auto alive = alive_;
    postToMain(
        [this, alive, dir] {
          if (!*alive) return;
          std::thread([this, alive, dir] {
            sched_param sp = {};
            if (sched_setscheduler(0, 5 /* SCHED_IDLE */, &sp) != 0) setpriority(PRIO_PROCESS, 0, 19);
            int64_t t0 = now_ns();
            auto games = std::make_shared<std::vector<Game>>(find(dir));
            if (g_development) printf("rondo: games: %zu found in %.0f ms\n", games->size(), double(now_ns() - t0) / 1e6);
            postToMain([this, alive, games] {
              if (*alive) show(*games);
            });
          }).detach();
        },
        350);
  }
  ~GamesScreen() override { *alive_ = false; }

 private:
  void show(const std::vector<Game>& games) {
    if (games.empty()) return list_.setMessage(tr("games.none"));
    std::vector<Row> rows;
    for (const Game& g : games) {
      const Midlet& m = g.midlet;
      Row r;
      r.title = m.name;
      r.subtitle = !m.vendor.empty() ? m.vendor : m.suite != m.name ? m.suite : "";
      if (!g.icon.empty()) r.thumb = g.icon;
      else r.tile = &tiles::games;
      std::string jar = m.jar, name = m.name, cls = m.className;
      r.onSelect = [jar, name, cls] { g_app->push(makeGamePlayer(jar, name, cls)); };
      rows.push_back(std::move(r));
    }
    list_.setRows(std::move(rows));
  }
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace

std::unique_ptr<Screen> makeGames() { return std::unique_ptr<Screen>(new GamesScreen()); }

}  // namespace rondo::shell
