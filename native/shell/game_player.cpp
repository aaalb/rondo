// A Java ME game running. The game is a MIDlet in a process of its own: Android's Dalvik (app_process, with
// no framework services) runs Rondo's MIDP runtime (native/games/runtime, as dex in games/runtime.jar), which
// runs the game's classes (its jar converted to dex) and draws them with Android's Skia. This screen starts
// that process, maps the file it draws into (two frames and a header, native/games/runtime/rondo/midp/
// Screen.java), shows the newest frame as a texture scaled to the screen, and sends it the buttons over a
// local socket.
//
// The buttons are a d-pad as the kernel sends them, press and release (Screen::onKey): Menu is up, Play
// down, Prev left, Next right and Center fire; the wheel is the two soft keys, one click each. Holding Menu
// for 1.5 s pauses the game and opens a card with Resume and Leave; the screen going off pauses it too.
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <GLES2/gl2.h>

#include "app.h"
#include "main_queue.h"
#include "screens.h"

extern char** environ;

namespace rondo::shell {

namespace {

constexpr int kWidth = 320, kHeight = 240;  // what the game's Canvas reports: the 320 x 240 games' size, 1.5 times on the screen
constexpr size_t kHeader = 64;
constexpr const char* kFrames = "/dev/rondo-game.fb";  // tmpfs: a frame never touches the flash
constexpr const char* kSocket = "rondo-game";          // abstract
constexpr int64_t kPauseHold = 1500 * kMs;  // Menu held this long: the pause card
constexpr int64_t kSoftGap = 200 * kMs;     // a wheel click is two pulses: one soft key per direction in this time

// what init.rc gives every process of Android's Java layer (this firmware's list)
const char* kBootClassPath =
    "BOOTCLASSPATH=/system/framework/core.jar:/system/framework/core-junit.jar:/system/framework/bouncycastle.jar:"
    "/system/framework/ext.jar:/system/framework/framework.jar:/system/framework/telephony-common.jar:/system/framework/mms-common.jar:"
    "/system/framework/android.policy.jar:/system/framework/services.jar:/system/framework/apache-xml.jar:"
    "/system/framework/mediatek-common.jar:/system/framework/mediatek-framework.jar:/system/framework/secondary-framework.jar:"
    "/system/framework/CustomProperties.jar:/system/framework/mediatek-telephony-common.jar:/system/framework/mediatek-op.jar";

std::string dataDir() { return g_prefsPath.substr(0, g_prefsPath.rfind('/') + 1); }

// the game's name for its files: its jar's, without the folder and the extension, plain characters only
std::string gameKey(const std::string& jar) {
  std::string n = jar.substr(jar.rfind('/') + 1);
  if (n.size() > 4) n.resize(n.size() - 4);
  for (char& c : n)
    if (!isalnum((unsigned char)c) && c != '-' && c != '_') c = '_';
  return n;
}

bool exists(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0;
}

// Starts a program. vfork: the process that draws has threads and a large map, and a fork would copy its
// page tables (and make every page of it copy on write) while the screen waits. The child runs on the
// parent's stack until it execs, so this is a function of its own and the child touches nothing else.
pid_t spawn(char* const argv[], char* const envp[], int log, int keepFd) {
  pid_t pid = vfork();
  if (pid == 0) {
    setpriority(PRIO_PROCESS, 0, 5);  // the game after the screen, which has to be on time
    if (log >= 0) dup2(log, 1), dup2(log, 2);
    // nothing else of Rondo's goes along: the screen, the GPU, the buttons and its sockets
    for (int fd = 3; fd < 256; fd++)
      if (fd != keepFd) close(fd);
    execve(argv[0], argv, envp);
    _exit(127);
  }
  return pid;
}

// Reaps a process that was told to end, and ends it by force when it doesn't: after its screen is gone
void reapLater(pid_t pid, int tries) {
  postToMain(
      [pid, tries] {
        int status;
        if (waitpid(pid, &status, WNOHANG) == pid) return;
        if (tries == 8) kill(pid, SIGKILL);  // it had 1.6 s to save and leave
        if (tries < 30) reapLater(pid, tries + 1);
      },
      200);
}

class GamePlayerScreen : public Screen {
 public:
  GamePlayerScreen(std::string jar, std::string name, std::string cls) : jar_(std::move(jar)), name_(std::move(name)), class_(std::move(cls)) {}
  ~GamePlayerScreen() override {
    *alive_ = false;
    stop();
    ui::destroyTexture(tex_);
  }
  std::string title() const override { return name_; }
  bool statusBar() const override { return false; }
  bool keepScreenOn() const override { return true; }

  void onShow() override {
    if (!started_) start();
    else if (state_ == State::Running && covered_ && !paused_) releaseGame();
    covered_ = false;
  }
  // another screen over the game (a warning): the game is paused as a phone does it for a call
  void onHide() override {
    if (state_ == State::Running && !paused_) holdGame();
    covered_ = true;
  }

  bool onKey(const InputEvent& ev) override {
    if (state_ == State::Failed || state_ == State::Converting) return false;  // nothing to play yet: Menu goes back as everywhere
    if (paused_) return pauseKey(ev);
    int code = 0;
    bool pulse = false;
    switch (ev.key) {
      case Key::Menu: code = -1; break;  // up
      case Key::Play: code = -2; break;  // down
      case Key::Prev: code = -3; break;  // left
      case Key::Next: code = -4; break;  // right
      case Key::Center: code = -5; break;  // fire
      case Key::WheelCcw: code = -6, pulse = true; break;  // the left soft key
      case Key::WheelCw: code = -7, pulse = true; break;   // the right soft key
      default: return false;
    }
    if (ev.key == Key::Menu) menuDown_ = ev.down ? ev.time : 0;
    if (pulse) {  // a wheel pulse is a press with no release, and a click is two of them: one soft key, both at once
      int64_t& last = softAt_[code == -6 ? 0 : 1];
      if (ev.time - last < kSoftGap) return true;
      last = ev.time;
      send("D " + std::to_string(code) + "\n");
      send("U " + std::to_string(code) + "\n");
    } else {
      send((ev.down ? "D " : "U ") + std::to_string(code) + "\n");
    }
    return true;
  }

  // The pause card: Resume, Volume (Prev and Next change it: a game takes the wheel for its soft keys), "Press *"
  // (what some games ask for when the player is stuck) and Leave. The wheel and Play choose a row, Center does
  // it, Menu goes back to the game.
  static constexpr int kRows = 4;
  enum Row { Resume, Volume, Star, Leave };
  bool pauseKey(const InputEvent& ev) {
    if (ev.key == Key::Menu) {
      if (!ev.down) {
        if (heldOpened_) heldOpened_ = false;  // the release of the hold that opened the card
        else resume();
      }
      return true;
    }
    if (!ev.down && ev.key != Key::Center) return true;
    switch (ev.key) {
      case Key::WheelCw:
      case Key::Play: choice_ = std::min(kRows - 1, choice_ + 1); break;
      case Key::WheelCcw: choice_ = std::max(0, choice_ - 1); break;
      case Key::Next:
      case Key::Prev:
        if (choice_ == Volume) {
          g_app->changeVolume(ev.key == Key::Next ? 1 : -1);
          gameLevel_ = g_prefs.gameVolume = g_app->volumeShown(g_player.state());  // kept for the next game
          savePrefsNow();
        }
        else choice_ = ev.key == Key::Next ? std::min(kRows - 1, choice_ + 1) : std::max(0, choice_ - 1);
        break;
      case Key::Center:
        if (ev.down) break;  // on release, as every Center
        if (choice_ == Resume) resume();
        else if (choice_ == Star) {
          resume();  // the key goes to the game running again, held a moment (a game may look at its keys once a frame)
          send("D 42\n");
          auto alive = alive_;
          postToMain(
              [this, alive] {
                if (*alive) send("U 42\n");
              },
              120);
        } else if (choice_ == Leave) {
          g_app->pop();  // the game is told to end as the screen goes (stop())
        }
        break;
      default: return false;
    }
    return true;
  }

  void pause() {
    if (paused_ || state_ != State::Running) return;
    paused_ = true;
    choice_ = 0;
    if (menuDown_) {  // the hold that opened it: its release is not a choice
      heldOpened_ = true;
      menuDown_ = 0;
      send("U -1\n");
    }
    holdGame();
  }
  void resume() {
    paused_ = false;
    releaseGame();
  }

  // The game waits: told to pause (its sound stops, its pauseApp runs), then stopped, because a game's own
  // thread need not heed that (Diamond Rush's kept running at a whole core, paused). Let go in the other order.
  void holdGame() {
    held_ = true;
    send("P\n");
    auto alive = alive_;
    pid_t pid = pid_;
    postToMain(
        [this, alive, pid] {
          if (*alive && held_ && pid_ == pid && pid > 0) kill(pid, SIGSTOP), frozen_ = true;
        },
        150);
  }
  void releaseGame() {
    held_ = false;
    if (frozen_ && pid_ > 0) kill(pid_, SIGCONT);
    frozen_ = false;
    send("R\n");
  }

  // A frame is drawn when the game has made a new one (a game draws 20 to 30 a second, and the screen
  // refreshes 60 times): the loop looks every 8 ms, which tick() answers by checking the frame count
  bool step(float) override { return state_ == State::Starting; }
  int64_t wakeAt() const override { return state_ == State::Running ? now_ns() + 8 * kMs : state_ == State::Converting ? now_ns() + 250 * kMs : 0; }
  bool tick(int64_t now) override {
    bool changed = false;
    if (state_ == State::Converting || state_ == State::Starting || state_ == State::Running) changed |= poll(now);
    if (state_ == State::Running && map_ && reinterpret_cast<const uint32_t*>(map_)[4] != seen_) changed = true;
    if (menuDown_ && !paused_ && now - menuDown_ >= kPauseHold) pause(), changed = true;
    // the screen went off (the Power key): the game waits, and the card is there when it wakes
    if (!paused_ && !screenDrawing() && state_ == State::Running) pause(), changed = true;
    return changed;
  }

  void draw(Env& e, float w, float h) override {
    e.c.layer(0);
    e.c.fill({0, 0, w, h}, rgb(0x000000));
    if (map_ && state_ == State::Running) upload();
    if (shown_ && tex_.id) {
      float sc = std::min(w / float(kWidth), h / float(kHeight));
      float dw = float(kWidth) * sc, dh = float(kHeight) * sc;
      e.c.layer(1);
      e.c.image(tex_, {(w - dw) / 2, (h - dh) / 2, dw, dh}, {0, 0, 1, 1}, 0, 0xffffffff);
    } else {
      std::string text = state_ == State::Failed ? failure_ : state_ == State::Converting ? tr("games.preparing") : tr("games.starting");
      Color ink = state_ == State::Failed ? rgb(0xff8a8a) : 0xb0ffffff;
      std::vector<Label> lines;  // a "\n" in a text starts a line
      float total = 0;
      for (size_t at = 0; at <= text.size();) {
        size_t nl = text.find('\n', at);
        lines.push_back(label(e, text.substr(at, nl == std::string::npos ? std::string::npos : nl - at), 14, false, w - e.dp(40)));
        total += float(lines.back().h);
        if (nl == std::string::npos) break;
        at = nl + 1;
      }
      float y = (h - total) / 2;
      e.c.layer(2);
      for (const Label& l : lines) drawLabel(e, l, (w - l.w) / 2, y, ink), y += float(l.h);
    }
    if (paused_) drawCard(e, w, h);
  }

 private:
  void drawCard(Env& e, float w, float h) {
    const Palette& p = e.p;
    Label title = label(e, tr("games.paused"), 15, true, w);
    std::string names[kRows] = {tr("games.resume"), tr("games.volume"), tr("games.pressStar"), tr("games.leave")};
    PlayerState ps = g_player.state();
    Label rows[kRows], value = label(e, std::to_string(g_app->volumeShown(ps)), 14, false, w);
    for (int i = 0; i < kRows; i++) rows[i] = label(e, names[i], 14, false, w);
    float rowH = float(e.dp(32)), cw = float(e.dp(250)), pad = float(e.dp(10));
    float ch = pad + float(title.h) + pad + kRows * rowH + pad;
    float x = (w - cw) / 2, y = (h - ch) / 2;
    e.c.layer(5);
    e.c.fill({0, 0, w, h}, 0x99000000);
    e.c.shape({x, y, cw, ch}, e.dpf(10), 0xf2262626);
    e.c.layer(6);
    drawLabel(e, title, x + (cw - float(title.w)) / 2, y + pad, rgb(0xffffff));
    for (int i = 0; i < kRows; i++) {
      float ry = y + pad + float(title.h) + pad + float(i) * rowH, rh = rowH - float(e.dp(4));
      e.c.layer(6);
      if (i == choice_) e.c.shape({x + pad, ry, cw - 2 * pad, rh}, e.dpf(7), p.accent);
      e.c.layer(7);
      float ty = ry + (rh - float(rows[i].h)) / 2;
      if (i == Volume) {
        drawLabel(e, rows[i], x + pad * 1.6f, ty, rgb(0xffffff));
        drawLabel(e, value, x + cw - pad * 1.6f - float(value.w), ty, rgb(0xffffff));
      } else {
        drawLabel(e, rows[i], x + (cw - float(rows[i].w)) / 2, ty, rgb(0xffffff));
      }
    }
    e.c.layer(0);
  }

  enum class State { Idle, Converting, Starting, Running, Failed };

  void fail(const std::string& why) {
    failure_ = why;
    state_ = State::Failed;
    stop();
  }

  // What the game needs first: its jar as dex, made once by the dexer on the Y1 (Convert, a minute at most
  // and shown as such), kept in the data folder under the jar's size and time, so a changed file is made again.
  void start() {
    started_ = true;
    struct stat st;
    std::string root = g_dashboardAssets, data = dataDir(), key = gameKey(jar_);
    std::string runtime = root + "/games/runtime.jar";
    if (!exists(runtime) || stat(jar_.c_str(), &st) != 0) return fail(tr("games.cantStart"));
    mkdir((data + "game-dex").c_str(), 0700);
    std::string name = key + "-" + std::to_string(int64_t(st.st_size)) + "-" + std::to_string(int64_t(st.st_mtime)) + ".dex.jar";
    dex_ = data + "game-dex/" + name;
    if (exists(dex_)) return launch();
    std::string dx = root + "/games/dx.jar";
    if (!exists(dx)) return fail(tr("games.notReady"));
    // the game's earlier conversions go: a game changed or put back is made again
    if (DIR* d = opendir((data + "game-dex").c_str())) {
      while (dirent* e = readdir(d))
        if (!strncmp(e->d_name, (key + "-").c_str(), key.size() + 1) && name != e->d_name) unlink((data + "game-dex/" + e->d_name).c_str());
      closedir(d);
    }
    std::vector<std::string> args = {"/system/bin/app_process", "-Xmx128m", "-Djava.class.path=" + runtime + ":" + dx, "/system/bin",
                                     "rondo.midp.tool.Convert", jar_, dex_};
    startedAt_ = now_ns();
    pid_ = run(args, data);
    if (pid_ < 0) return fail(tr("games.cantStart"));
    state_ = State::Converting;
    nextTry_ = 0;
  }

  // the program started with Android's environment, its output in the game's log
  pid_t run(std::vector<std::string>& args, const std::string& data) {
    rename((data + "game.log").c_str(), (data + "game.log.1").c_str());  // the run before keeps its log
    int log = open((data + "game.log").c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(&a[0]);
    argv.push_back(nullptr);
    // The environment init gave Rondo is the one the game needs (the property workspace's descriptor, the
    // Android folders, BOOTCLASSPATH), except for what is Rondo's own: its libraries and its switches. A game
    // without ANDROID_PROPERTY_WORKSPACE has no system properties, and its first call to a service never
    // finds one.
    std::vector<std::string> env = {"LD_LIBRARY_PATH=/vendor/lib:/system/lib"};
    bool haveBoot = false;
    for (char** e = environ; e && *e; e++) {
      if (!strncmp(*e, "LD_LIBRARY_PATH=", 16) || (!strncmp(*e, "RONDO_", 6) && strncmp(*e, "RONDO_GAME_", 11))) continue;
      haveBoot |= !strncmp(*e, "BOOTCLASSPATH=", 14);
      env.push_back(*e);
    }
    if (!haveBoot) env.push_back(kBootClassPath);
    int keepFd = -1;  // the property workspace's, named in that variable: the game inherits and uses it
    if (const char* ws = getenv("ANDROID_PROPERTY_WORKSPACE")) keepFd = atoi(ws);
    std::vector<char*> envp;
    for (std::string& s : env) envp.push_back(&s[0]);
    envp.push_back(nullptr);
    pid_t pid = spawn(argv.data(), envp.data(), log, keepFd);
    if (log >= 0) close(log);
    return pid;
  }

  // Games are loud: the music volume goes to the game's own step (Prefs::gameVolume, 3 at first, the pause card
  // changes it) while one is on screen, and comes back after. Music playing waits, as it does for an audiobook.
  void enterGameSound() {
    PlayerState ps = g_player.state();
    volumeBefore_ = ps.volume;
    gameLevel_ = std::min(g_prefs.gameVolume, ps.volumeMax > 0 ? ps.volumeMax : 13);
    if (gameLevel_ != ps.volume) g_player.changeVolume(gameLevel_ - ps.volume);
    if (ps.playing) g_player.pause(), musicWas_ = true;
  }
  void leaveGameSound() {
    if (volumeBefore_ < 0) return;
    if (volumeBefore_ != gameLevel_) g_player.changeVolume(volumeBefore_ - gameLevel_);
    if (musicWas_) g_player.play();
    volumeBefore_ = -1, musicWas_ = false;
  }

  // the game itself, once its dex is there
  void launch() {
    std::string root = g_dashboardAssets, data = dataDir(), key = gameKey(jar_);
    std::string runtime = root + "/games/runtime.jar", save = data + "games/" + key;
    mkdir((data + "games").c_str(), 0700);
    mkdir(save.c_str(), 0700);
    // the frame file: a header and two frames, made here so the game and Rondo map the same size
    size_t size = kHeader + 2 * size_t(kWidth) * kHeight * 4;
    int fd = open(kFrames, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || ftruncate(fd, off_t(size)) != 0) return fail(tr("games.cantStart"));
    void* m = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (m == MAP_FAILED) return fail(tr("games.cantStart"));
    map_ = static_cast<uint8_t*>(m);
    mapSize_ = size;
    // the game's jar is on the class path too, for the resources a game asks of classes that have no jar
    std::vector<std::string> args = {"/system/bin/app_process", "-Djava.class.path=" + runtime + ":" + jar_, "/system/bin", "rondo.midp.Main", dex_,
                                     jar_, class_, kFrames, kSocket, std::to_string(kWidth), std::to_string(kHeight), save};
    launchedAt_ = now_ns();
    pid_ = run(args, data);
    if (pid_ < 0) return fail(tr("games.cantStart"));
    enterGameSound();
    if (g_development) printf("rondo: game: started in %.1f ms (the screen waited for that)\n", double(now_ns() - launchedAt_) / 1e6);
    state_ = State::Starting;
    nextTry_ = 0;
  }

  // the socket: asked for until the game listens; then what it says, a line at a time
  bool poll(int64_t now) {
    int status;
    if (state_ == State::Converting) {
      if (waitpid(pid_, &status, WNOHANG) != pid_) return false;
      pid_ = -1;
      if (g_development) printf("rondo: game: converted in %.1f s (status %d)\n", double(now_ns() - startedAt_) / 1e9, status);
      if (exists(dex_)) launch();
      else fail(tr("games.cantPrepare"));
      return true;
    }
    if (waitpid(pid_, &status, WNOHANG) == pid_) {
      pid_ = -1;
      if (shown_) g_app->pop();    // the game ended itself without a word (a crash after it ran)
      else fail(tr("games.cantStart"));
      return true;
    }
    if (sock_ < 0) {
      if (now < nextTry_) return false;
      nextTry_ = now + 100 * kMs;
      int s = socket(AF_UNIX, SOCK_STREAM, 0);
      sockaddr_un a;
      memset(&a, 0, sizeof(a));
      a.sun_family = AF_UNIX;
      memcpy(a.sun_path + 1, kSocket, strlen(kSocket));  // abstract: a leading NUL
      socklen_t len = socklen_t(offsetof(sockaddr_un, sun_path) + 1 + strlen(kSocket));
      if (connect(s, reinterpret_cast<sockaddr*>(&a), len) != 0) {
        close(s);
        return false;
      }
      fcntl(s, F_SETFL, O_NONBLOCK);
      sock_ = s;
      state_ = State::Running;
      return true;
    }
    char buf[64];
    ssize_t n = read(sock_, buf, sizeof(buf));
    if (n > 0) {
      for (ssize_t i = 0; i < n; i++)
        if (buf[i] == 'X') {  // the game ended itself (MIDlet.notifyDestroyed)
          g_app->pop();
          return true;
        }
    } else if (n == 0) {  // it hung up: gone
      close(sock_);
      sock_ = -1;
      g_app->pop();
      return true;
    }
    return false;
  }

  void send(const std::string& line) {
    if (sock_ >= 0 && write(sock_, line.data(), line.size()) < 0 && errno != EAGAIN) {
      // the reader of tick() finds it gone
    }
  }

  // the newest frame into the texture (two slots, so the one named ready is never written meanwhile)
  void upload() {
    const uint32_t* head = reinterpret_cast<const uint32_t*>(map_);
    if (head[0] != 0x42464752 || head[4] == 0 || head[4] == seen_) return;
    seen_ = head[4];
    if (!tex_.id) tex_ = ui::createTexture(kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, true);
    glBindTexture(GL_TEXTURE_2D, tex_.id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE,
                    map_ + kHeader + size_t(head[3] & 1) * kWidth * kHeight * 4);
    if (!shown_ && g_development) printf("rondo: game: first frame %.0f ms after it was started\n", double(now_ns() - launchedAt_) / 1e6);
    shown_ = true;
  }

  void stop() {
    leaveGameSound();
    if (frozen_ && pid_ > 0) kill(pid_, SIGCONT);  // it has to hear that it is told to end
    frozen_ = false;
    if (sock_ >= 0) {
      send("Q\n");
      close(sock_);
      sock_ = -1;
    }
    if (pid_ > 0) {
      reapLater(pid_, 0);
      pid_ = -1;
      if (state_ == State::Converting && !dex_.empty()) unlink((dex_ + ".part.jar").c_str()), unlink((dex_ + ".classes.jar").c_str());
    }
    if (map_) {
      munmap(map_, mapSize_);
      map_ = nullptr;
      unlink(kFrames);
    }
  }

  std::string jar_, name_, class_, failure_, dex_;
  State state_ = State::Idle;
  bool started_ = false, covered_ = false, paused_ = false, heldOpened_ = false, shown_ = false, held_ = false, frozen_ = false;
  int choice_ = 0;  // the pause card's row
  int volumeBefore_ = -1, gameLevel_ = 0;  // the music volume before the game, and the step it is at meanwhile
  bool musicWas_ = false;                  // the music was playing: it plays again after
  int64_t softAt_[2] = {0, 0};
  pid_t pid_ = -1;
  int sock_ = -1;
  int64_t nextTry_ = 0, menuDown_ = 0, startedAt_ = 0, launchedAt_ = 0;
  uint8_t* map_ = nullptr;
  size_t mapSize_ = 0;
  uint32_t seen_ = 0;
  ui::Texture tex_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace

std::unique_ptr<Screen> makeGamePlayer(const std::string& jar, const std::string& name, const std::string& className) {
  return std::unique_ptr<Screen>(new GamePlayerScreen(jar, name, className));
}

}  // namespace rondo::shell
