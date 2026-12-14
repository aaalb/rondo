// The YouTube Music building blocks and Up next; see music_list.h.
#include "music_list.h"

#include "downloads.h"
#include "video_places.h"
#include "podcasts.h"

#include <math.h>
#include <stdio.h>

namespace rondo::shell {
namespace {

constexpr Color white = 0xffffffff;

Color darker(Color c, float f) {
  return rgb(uint32_t(((c >> 16) & 0xff) * f) << 16 | uint32_t(((c >> 8) & 0xff) * f) << 8 | uint32_t((c & 0xff) * f));
}

}  // namespace

void darkHeader(Env& e, float w, const std::string& title, HeaderLogo logo, Color titleColor, float heightUnits) {
  int h = e.dp(heightUnits), pad = e.dp(10);
  float x = float(pad);
  e.c.layer(4);
  if (logo != HeaderLogo::None) {
    int s = e.dp(16);
    Rect r{x, float((h - s) / 2), float(s), float(s)};
    if (logo == HeaderLogo::Music) e.icons.musicLogo(e.c, r);
    else if (logo == HeaderLogo::Video) e.icons.videoLogo(e.c, {r.x, r.y + float((s - e.dp(11)) / 2), float(s), float(e.dp(11))});
    else e.icons.draw(e.c, Icon::Wifi, r, white);
    x += s + e.dp(7);
  }
  // YouTube's lists: the battery alone (as its home and Shorts); the others the whole group
  float iconsLeft = logo == HeaderLogo::Video ? batteryIcon(e, w - pad, h, e.p.darkMuted) : statusIcons(e, w - pad, h, e.p.darkMuted);
  Label t = label(e, title, 14, true, iconsLeft - x);
  drawLabel(e, t, x, float((h - t.h) / 2), titleColor);
}

void Ambient::follow(Env& e, const std::string& thumb, int artPx, int artPxH) {
  bool has = false;
  Color c = 0;
  if (!thumb.empty()) {
    if (!artColor(e, thumb, artPx, &c, artPxH)) return;  // not decoded yet: the current color stays
    has = true;
  }
  if (has == has_ && (!has || c == shown_)) return;
  hadFrom_ = has_, from_ = shown_;
  has_ = has, shown_ = c;
  fade_.begin(0, 1, e.now, 200 * kMs, easeInOutCubic);
}

void Ambient::fill(Env& e, Rect r, bool has, Color c, float alpha) {
  e.c.pushAlpha(alpha);
  if (!has) {
    e.c.fill(r, e.p.dark);
  } else {  // GradientDrawable TOP_BOTTOM with three colors: the middle one halfway
    float half = floorf(r.h / 2);
    e.c.fillGradient({r.x, r.y, r.w, half}, darker(c, 0.55f), darker(c, 0.22f));
    e.c.fillGradient({r.x, r.y + half, r.w, r.h - half}, darker(c, 0.22f), e.p.dark);
  }
  e.c.popAlpha();
}

Color Ambient::colorAt(Env& e, float y, float h) const {
  auto at = [&](bool has, Color c) -> Color {
    if (!has) return e.p.dark;
    float half = floorf(h / 2);
    return y < half ? mix(darker(c, 0.55f), darker(c, 0.22f), y / half) : mix(darker(c, 0.22f), e.p.dark, (y - half) / (h - half));
  };
  Color now = at(has_, shown_);
  return fade_.running(e.now) ? mix(at(hadFrom_, from_), now, fade_.at(e.now)) : now;
}

void Ambient::draw(Env& e, Rect r) {
  e.c.layer(0);
  if (fade_.running(e.now)) {
    fill(e, r, hadFrom_, from_, 1);
    fill(e, r, has_, shown_, fade_.at(e.now));
  } else {
    fill(e, r, has_, shown_, 1);
  }
}

namespace {
bool isContainer(const std::string& kind) { return kind == "playlist" || kind == "album" || kind == "artist" || kind == "podcast"; }
}  // namespace

std::string httpProblem(int status, const std::string& path) {
  if (status == 0) return directMode() ? tr("songList.noYouTube") : tr("songList.noServer");
  // 502 and 504: YouTube didn't answer the source (direct mode's own routes answer 502 when it can't
  // connect: "HTTP 502 for /music/home" told nobody anything)
  if (status == 502 || status == 504) return directMode() ? tr("songList.noYouTube") : tr("songList.serverNoYouTube", {{"status", status}});
  return tr("songList.httpStatus", {{"status", status}, {"path", path}});
}

std::string offlineOr(const std::string& problem) {
  if (!directMode() && g_config.server.url.empty()) return tr("songList.noServerYet");
  if (!g_app->status().online) return tr("songList.noWifi");
  if (std::string old = serverUpdateNeeded(); !old.empty()) return old;  // a server too old for this Rondo
  return tr("songList.tryAgain", {{"problem", problem}});
}

void openMusicItem(const Item& item, const std::vector<Item>& siblings) {
  if (isContainer(item.kind)) return openMusicContainer(item);
  if (item.kind == "episode") {  // spoken word, by itself: the music waits for it (podcasts.h)
    playEpisode(episodeOf(item));
    return openNowPlaying();
  }
  std::vector<Item> playable;
  int at = -1;
  for (const Item& s : siblings)
    if (!isContainer(s.kind) && s.kind != "episode") {
      if (at < 0 && s.id == item.id) at = int(playable.size());  // the first copy, as indexOf
      playable.push_back(s);
    }
  if (at < 0) at = 0;
  playStreams(playable, at);
  openNowPlaying();
}

std::vector<Row> musicRows(const std::vector<Item>& items, std::function<std::vector<Item>()> queue) {
  std::vector<Row> rows;
  for (const Item& it : items) {
    Row r;
    r.title = it.title;
    r.subtitle = it.subtitle;
    bool container = isContainer(it.kind);
    r.trailing = container || it.durationSec < 0 ? "" : formatTime(it.durationSec);
    r.thumb = it.thumb;
    r.chevron = container;
    Item item = it;
    r.onSelect = [item, queue] { openMusicItem(item, queue()); };
    if (it.kind == "episode") r.onLongSelect = [item] { openEpisodeMenu(episodeOf(item)); };
    else if (!container) r.onLongSelect = [item] { openSongMenu(item); };
    if (!container && !it.id.empty() && it.id[0] != '/') r.ahead = it.id;
    if (!container && !it.id.empty()) r.song = it.id[0] == '/' ? it.id : streamPath(it);  // as the queue has it
    rows.push_back(std::move(r));
  }
  return rows;
}

std::vector<Card> musicCards(const std::vector<Item>& items, std::function<std::vector<Item>()> queue) {
  std::vector<Card> cards;
  for (const Item& it : items) {
    Card c;
    c.shape = it.kind == "video" ? Card::Shape::Wide : it.kind == "artist" ? Card::Shape::Round : Card::Shape::Square;
    c.title = it.title, c.subtitle = it.subtitle, c.thumb = it.thumb;
    Item item = it;
    c.onSelect = [item, queue] { openMusicItem(item, queue()); };
    if (it.kind == "episode") c.onLongSelect = [item] { openEpisodeMenu(episodeOf(item)); };
    else if (!isContainer(it.kind)) c.onLongSelect = [item] { openSongMenu(item); };
    if (!isContainer(it.kind) && !it.id.empty() && it.id[0] != '/') c.ahead = it.id;
    cards.push_back(std::move(c));
  }
  return cards;
}

namespace {
// a started video's options (hold center on its row): Resume, Start again, and a YouTube video's Download
class VideoMenuScreen : public MusicListScreen {
 public:
  explicit VideoMenuScreen(Item video) : MusicListScreen(video.title) {
    std::vector<Row> rows;
    auto add = [&](const std::string& title, const Tile& tile, std::string subtitle, std::function<void()> f) {
      Row r;
      r.title = title, r.tile = &tile, r.subtitle = std::move(subtitle);
      r.onSelect = std::move(f);
      rows.push_back(std::move(r));
    };
    std::string key = videoPlaceKey(video);
    add(tr("book.resume"), tiles::resume, videoLeftText(key, video.durationSec), [video] {
      g_app->pop();
      openVideo(video);
    });
    add(tr("book.startAgain"), tiles::startAgain, "", [video, key] {
      videoStartAgain(key);
      g_app->pop();
      openVideo(video);
    });
    if (!video.id.empty() && video.id[0] != '/')
      add(tr("songList.download"), tiles::downloads, "", [video] {
        g_app->pop();
        askDownload(video);
      });
    list_.setRows(std::move(rows));
  }
  void draw(Env& e, float w, float h) override {
    now_ = e.now;
    ambient_.draw(e, {0, 0, w, h});
    darkHeader(e, w, title_, HeaderLogo::Video);
    float top = float(e.dp(31));
    list_.layout(e, w, h - top);
    list_.draw(e, 0, top);
    e.c.layer(0);
  }
};
}  // namespace

// hold center on a video's row: its options once it's started, else (YouTube's) Download
void videoRowHold(const Item& item) {
  bool card = !item.id.empty() && item.id[0] == '/';
  if (videoHasPlace(videoPlaceKey(item))) return g_app->push(std::unique_ptr<Screen>(new VideoMenuScreen(item)));
  if (!card) askDownload(item);
}

std::vector<Row> videoRows(const std::vector<Item>& items) {
  std::vector<Row> rows;
  for (const Item& it : items) {
    Row r;
    r.title = it.title;
    r.subtitle = it.subtitle;
    r.trailing = it.durationSec < 0 ? "" : formatTime(it.durationSec);
    r.thumb = it.thumb;
    r.place = videoPlaceKey(it), r.placeLen = it.durationSec, r.placePct = it.watchedPct;
    Item item = it;
    r.onSelect = [item] { openVideo(item); };
    r.onLongSelect = [item] { videoRowHold(item); };
    if (!it.id.empty() && it.id[0] != '/') r.ahead = it.id;
    rows.push_back(std::move(r));
  }
  return rows;
}

void askDownload(const Item& item) {
  if (!downloadedFile(item.id).empty()) return g_app->toast(tr("songList.alreadyOnCard"));
  int now = g_prefs.videoQuality ? g_prefs.videoQuality : 480;
  g_app->push(makeChoice(
      tr("songList.download"), {{"720p", "720"}, {"480p", "480"}, {"360p", "360"}}, [now] { return std::to_string(now); },
      [item](const std::string& v) { downloadVideo(item, atoi(v.c_str())); },
      [](const std::string& v) { return v == "720" ? tr("songList.mostRoom") : v == "360" ? tr("songList.leastRoom") : std::string(); }));
}

bool miniPlayerShown() {
  PlayerState s = g_player.state();
  return s.index >= 0 && s.path[0] && !s.video;  // a song, not a video (1.0.x: !isVideo)
}

void miniPlayer(Env& e, Rect r) {
  PlayerState s = g_player.state();
  std::string path = s.path;
  e.c.layer(5);
  e.c.fill(r, 0xfa212121);
  int line = e.dp(2);
  e.c.layer(6);
  progressBar(e, {r.x, r.y, r.w, float(line)}, 0x3cffffff, white, s.durationMs > 0 ? float(s.positionMs) / s.durationMs : 0, 0, 2);
  float rowY = r.y + line, rowH = r.h - line;
  int art = e.dp(24), icon = e.dp(12);
  float ax = r.x + e.dp(6);
  Rect ar{ax, rowY + float((int(rowH) - art) / 2), float(art), float(art)};
  e.c.shape(ar, e.dpf(3), e.p.raised);
  float a = 0;
  if (const Texture* t = e.covers.get(artOf(path, 0), art, art, 0, e.now, &a)) e.c.image(*t, ar, {0, 0, 1, 1}, e.dpf(3), withAlpha(white, a));
  e.c.layer(7);
  float ix = r.x + r.w - e.dp(12) - icon;
  e.icons.draw(e.c, s.playing ? Icon::Pause : Icon::Play, {ix, rowY + float((int(rowH) - icon) / 2), float(icon), float(icon)}, white);
  float cx = ax + art + e.dp(8), cw = ix - e.dp(8) - cx;
  SongInfo song = songInfo(path);
  Label t = label(e, song.title, 12, true, cw), sub = label(e, firstAndRest(song.subtitle).first, 10, false, cw);
  int colH = t.h + e.dp(1) + sub.h;
  float ty = rowY + float((int(rowH) - colH) / 2);
  drawLabel(e, t, cx, ty, white);
  drawLabel(e, sub, cx, ty + t.h + e.dp(1), e.p.darkMuted);
}

bool MusicListScreen::onAction(Action a, int steps) {
  switch (a) {
    case Action::Down: return list_.down(steps);
    case Action::Up: return list_.up(steps);
    case Action::Select: return list_.select();
    case Action::LongSelect: return list_.longSelect();
    default: return false;
  }
}

void TabbedListScreen::focusTabsFromTop() {
  list_.onTopReached = [this] {
    focused_ = active_;
    list_.active = false;
    return true;
  };
}

bool TabbedListScreen::tick(int64_t now) {
  bool tabs = syncTabs();
  // Wi-Fi back while the list shows why it couldn't load (or is still loading): load it again
  bool online = g_app->status().online, again = online && !wasOnline_ && list_.rows().empty();
  wasOnline_ = online;
  if (again) load(active_);
  return MusicListScreen::tick(now) || tabs || again;
}

bool TabbedListScreen::syncTabs() {
  std::vector<std::string> want = wantedTabs();
  if (want == tabs_) return false;
  tabs_ = want;
  int search = int(tabs_.size());
  if (focused_ > search) focused_ = search;
  if (active_ >= search) load(0);  // its tab went: Home
  return true;
}

bool TabbedListScreen::onAction(Action a, int steps) {
  if (focused_ < 0) {
    if (list_.rows().empty() && a == Action::Select) {  // a message: center tries again
      load(active_);
      return true;
    }
    return MusicListScreen::onAction(a, steps);
  }
  int search = int(tabs_.size());
  switch (a) {
    case Action::Up: focused_ = (focused_ + search) % (search + 1); return true;
    case Action::Down: focused_ = (focused_ + 1) % (search + 1); return true;
    case Action::Select: {
      int f = focused_;
      focused_ = -1;
      list_.active = true;
      if (f == search) openSearch();
      else load(f);
      return true;
    }
    default: return false;
  }
}

float TabbedListScreen::drawPills(Env& e, float x, int H, float screenH) {
  int ph = e.dp(21), py = (H - ph) / 2;
  // Pill (Widgets.kt): GradientDrawable, rounded 12 units, white when active, else white at 60/255;
  // focused, a 2-unit red stroke over it. Inside the ring the fill is drawn over what is behind the
  // header there (the ambient color), as Android blends it.
  const Color translucent = 0x3cffffff;
  Color behind = ambient_.colorAt(e, float(H) / 2, screenH);
  Color inside = mix(behind, rgb(0xffffff), 60.f / 255.f);
  auto pill = [&](Rect r, bool active, bool ring) {
    float radius = std::min(e.dpf(12), r.h / 2);
    e.c.layer(2);
    if (ring) {
      int t = e.dp(2);
      e.c.shape(r, radius, e.p.red);
      e.c.shape({r.x + t, r.y + t, r.w - 2 * t, r.h - 2 * t}, std::max(0.f, radius - t), active ? rgb(0xffffff) : inside);
    } else {
      e.c.shape(r, radius, active ? rgb(0xffffff) : translucent);
    }
  };
  for (int i = 0; i < int(tabs_.size()); i++) {
    bool active = i == active_;
    Label l = label(e, tabs_[size_t(i)], 12.5f, active);
    int pw = l.w + 2 * e.dp(10);
    pill({x, float(py), float(pw), float(ph)}, active, i == focused_);
    e.c.layer(4);
    drawLabel(e, l, centerText(x, float(pw), l.w), float(py + ((ph - l.h) >> 1)), active ? e.p.dark : rgb(0xffffff));
    x += pw + e.dp(5);
  }
  // the search button: a round pill with the magnifier
  pill({x, float(py), float(ph), float(ph)}, false, focused_ == int(tabs_.size()));
  e.c.layer(4);
  int s = e.dp(11);
  e.icons.draw(e.c, Icon::Search, {x + float((ph - s) / 2), float(py + (ph - s) / 2), float(s), float(s)}, rgb(0xffffff));
  return x + ph;
}

bool MusicListScreen::step(float dt) { return list_.step(dt) || ambient_.fading(now_); }

bool MusicListScreen::tick(int64_t now) {
  now_ = now;
  // the mini player's song, state and progress line (1.0.x's onTick)
  PlayerState s = g_player.state();
  char sig[64];
  snprintf(sig, sizeof(sig), "%d %d %d %lld", s.index, s.playing, s.count,
           (long long)(s.durationMs > 0 ? s.positionMs * 480 / s.durationMs : 0));
  std::string v = std::string(s.path) + sig;
  if (v == miniSig_) return false;
  miniSig_ = v;
  return true;
}

void MusicListScreen::draw(Env& e, float w, float h) {
  now_ = e.now;
  const Row* sel = list_.selectedRow();
  std::string thumb;
  if (sel) {
    Row filled = *sel;
    if (list_.fill && !filled.header) list_.fill(list_.selected(), filled);
    thumb = filled.thumb;
  }
  ambient_.follow(e, thumb, e.dp(34));
  ambient_.draw(e, {0, 0, w, h});
  darkHeader(e, w, title_, HeaderLogo::Music);
  float top = float(e.dp(31));
  bool mini = miniPlayerShown();
  float bottom = mini ? float(e.dp(kMiniPlayer)) : 0;
  list_.layout(e, w, h - top - bottom);
  list_.draw(e, 0, top);
  if (mini) miniPlayer(e, {0, h - bottom, w, bottom});
  e.c.layer(0);
}

namespace {

// QueueScreen: Up next, with shuffle and repeat (Now Playing's options).
// Up next (Now Playing's options): the queue as the player follows it, from the song heard on, in a
// shell list like the library's. Center plays that song; held, Play next or Remove from Up next. With
// Repeat all, the songs before the one heard follow after the last.
class QueueScreen : public ShellListScreen {
 public:
  QueueScreen() : ShellListScreen(tr("songList.upNext")) { render(); }
  // Move (a song held): the song rides the wheel up and down among those still to come; center puts
  // it there, Menu leaves it where it was
  void startMove(int index) {
    auto it = std::find(items_.begin(), items_.end(), index);
    if (it == items_.end() || it == items_.begin()) return;
    int j = int(it - items_.begin());
    if (j >= forward_) return;
    moving_ = j, movingIndex_ = index;
    list_.selectIndex(first_ + j);
  }
  bool onAction(Action a, int steps) override {
    if (moving_ < 0) return ShellListScreen::onAction(a, steps);
    switch (a) {
      case Action::Down:
      case Action::Up: {
        int dir = a == Action::Down ? 1 : -1;
        for (int n = 0; n < std::max(1, steps); n++) {
          int to = moving_ + dir;
          if (to < 1 || to >= forward_) break;  // below the song heard, above the end (or Repeat all's turn)
          std::swap(items_[size_t(moving_)], items_[size_t(to)]);
          moving_ = to;
        }
        list_.selectIndex(first_ + moving_);
        return true;
      }
      case Action::Select: {
        int after = items_[size_t(moving_ - 1)];
        moving_ = -1;
        g_player.upcomingAfter(movingIndex_, after);
        return true;  // tick() draws the new order once the player has it
      }
      case Action::Back:
        moving_ = -1;
        render();
        return true;
      case Action::LongSelect:
      case Action::LongSelectEnd:
        return true;
      default:
        return false;
    }
  }
  bool tick(int64_t) override {
    if (moving_ >= 0) {  // the song heard changed meanwhile: the move is off
      if (g_player.state().trackSerial == serial_) return false;
      moving_ = -1;
    }
    PlayerState s = g_player.state(true);
    uint64_t key = orderKey(s);
    if (key == key_) return false;
    render();
    return true;
  }

 private:
  static uint64_t orderKey(const PlayerState& s) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    mix(uint32_t(s.pos)), mix(uint32_t(s.count)), mix(uint32_t(s.shuffle)), mix(uint32_t(s.repeat)), mix(s.trackSerial);
    for (int i = 0; i < s.count && i < kMaxQueue; i++) mix(uint32_t(s.order[i]));
    return h;
  }
  void render() {
    PlayerState s = g_player.state(true);
    key_ = orderKey(s);
    serial_ = s.trackSerial;
    if (!g_player.active()) return list_.setMessage(tr("songList.nothingPlaying"));
    const auto& q = g_player.queue();
    // the order from the song heard on (the order holds only the songs still in it)
    std::vector<int> next;
    int n = std::min<int>(s.count, kMaxQueue);
    for (int i = std::max(0, s.pos); i < n; i++) next.push_back(s.order[i]);
    forward_ = int(next.size());
    if (s.repeat == 1)
      for (int i = 0; i < s.pos && i < n; i++) next.push_back(s.order[i]);
    if (std::any_of(next.begin(), next.end(), [&](int k) { return k < 0 || size_t(k) >= q.size(); })) return list_.setMessage(tr("songList.nothingPlaying"));
    items_ = next;
    std::vector<Row> rows;
    Row sh;
    sh.title = tr("library.shuffle");
    sh.trailing = s.shuffle ? tr("common.on") : tr("common.off");
    sh.tile = &tiles::shuffle;
    sh.onSelect = [] {
      g_player.setShuffle(!g_player.state().shuffle);
    };
    rows.push_back(sh);
    Row rp;
    rp.title = tr("songList.repeat");
    rp.trailing = s.repeat == 1 ? tr("songList.repeatAll") : s.repeat == 2 ? tr("songList.repeatOne") : tr("common.off");
    rp.tile = &tiles::repeat;
    rp.onSelect = [] {
      int r = g_player.state().repeat;
      g_player.setRepeat(r == 0 ? 1 : r == 1 ? 2 : 0);
    };
    rows.push_back(rp);
    Row head;
    head.header = true;
    head.title = tr("songList.queueHeader", {{"count", next.size()}});
    rows.push_back(head);
    first_ = int(rows.size());
    for (size_t j = 0; j < next.size(); j++) {
      Row r;
      int k = next[j];
      bool heard = j == 0 && k == s.index;
      r.onSelect = [k, heard] {
        if (!heard) g_player.jumpTo(k);
        g_app->pop();
      };
      bool movable = int(j) < forward_;
      if (!heard) r.onLongSelect = [this, k, movable] { g_app->push(std::unique_ptr<Screen>(new UpcomingMenu(this, k, movable))); };
      rows.push_back(std::move(r));
    }
    // each row's text and artwork filled in when it is drawn (a queue of 821 songs costs nothing)
    list_.fill = [this](int i, Row& r) {
      if (i < first_) return;
      size_t j = size_t(i - first_);
      const auto& queue = g_player.queue();
      if (j >= items_.size() || size_t(items_[j]) >= queue.size()) return;
      const std::string& path = queue[size_t(items_[j])];
      SongInfo song = songInfo(path);
      r.title = song.title;
      r.subtitle = song.subtitle;
      r.thumb = artOf(path, 0);
      r.song = path;
      if (int(j) == moving_) r.subtitle = tr("songList.moveHint");
      if (j == 0) r.trailing = tr("songList.playing");
      else if (const Item* it = isStream(path) ? streamItem(path) : nullptr) r.trailing = it->durationSec >= 0 ? formatTime(it->durationSec) : "";
      else if (const Track* t = g_library.find(path)) r.trailing = t->durationSec >= 0 ? formatTime(t->durationSec) : "";
    };
    list_.setRows(std::move(rows), true);
  }

  // a song still to come, held: Play next, Remove from Up next
  class UpcomingMenu : public ShellListScreen {
   public:
    UpcomingMenu(QueueScreen* queue, int index, bool movable) : ShellListScreen(songInfo(g_player.queue()[size_t(index)]).title) {
      std::vector<Row> rows;
      if (movable) {
        Row m;
        m.title = tr("songList.move");
        m.tile = &tiles::moveTo;
        m.onSelect = [queue, index] {
          g_app->pop();  // back to Up next, the song in hand
          queue->startMove(index);
        };
        rows.push_back(m);
      }
      Row a;
      a.title = tr("playlists.song.playNext");
      a.tile = &tiles::nowPlaying;
      a.onSelect = [index] {
        g_player.upcomingNext(index);
        g_app->pop();
      };
      rows.push_back(a);
      Row b;
      b.title = tr("songList.removeFromUpNext");
      b.tile = &tiles::del;
      b.onSelect = [index] {
        g_player.dropUpcoming(index);
        g_app->pop();
      };
      rows.push_back(b);
      list_.setRows(std::move(rows));
    }
  };

  std::vector<int> items_;  // each song row's queue index
  int forward_ = 0;         // the rows from the song heard to the order's end (after them, Repeat all's turn)
  int moving_ = -1, movingIndex_ = -1;  // Move: the row the song is at now, and its queue index
  uint32_t serial_ = 0;
  uint64_t key_ = 0;
  int first_ = 3;
};

}  // namespace

std::unique_ptr<Screen> makeQueue() { return std::unique_ptr<Screen>(new QueueScreen()); }

}  // namespace rondo::shell
