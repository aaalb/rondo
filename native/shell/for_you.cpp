// for_you.h.
#include "for_you.h"

#include <stdio.h>
#include <time.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>

#include <yyjson.h>

#include "app.h"
#include "kit.h"

namespace rondo::shell {
namespace {

constexpr int kKeep = 3 * 3600 * 1000;  // the answers kept: 3 hours
constexpr size_t kHistory = 30;         // streamed songs remembered
constexpr size_t kNewFrom = 5, kMoreFrom = 3;  // artists for New from your artists; their own sections

struct Heard {
  Item item;
  int64_t at = 0;  // ms since 1970
};
std::vector<Heard> g_heard;
bool g_heardRead = false;

std::string historyFile() { return g_prefsPath.substr(0, g_prefsPath.rfind('/') + 1) + "stream-history.txt"; }
int64_t nowMs() {
  struct timespec t;
  clock_gettime(CLOCK_REALTIME, &t);
  return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}
// a field of the file: no tab or line break in it
std::string clean(std::string s) {
  for (char& c : s)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return s;
}
std::vector<std::string> split(const std::string& line) {
  std::vector<std::string> out(1);
  for (char c : line)
    if (c == '\t') out.emplace_back();
    else out.back() += c;
  return out;
}

// the file: one song a line, the latest first: at, id, title, subtitle, thumb, seconds
void readHistory() {
  if (g_heardRead) return;
  g_heardRead = true;
  FILE* f = fopen(historyFile().c_str(), "rb");
  if (!f) return;
  char buf[4096];
  while (fgets(buf, sizeof buf, f)) {
    std::string line = buf;
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
    std::vector<std::string> v = split(line);
    if (v.size() < 6 || v[1].empty()) continue;
    Heard h;
    h.at = atoll(v[0].c_str());
    h.item.kind = "song", h.item.id = v[1], h.item.title = v[2], h.item.subtitle = v[3], h.item.thumb = v[4];
    h.item.durationSec = atoi(v[5].c_str());
    g_heard.push_back(std::move(h));
  }
  fclose(f);
}
void writeHistory() {
  std::string tmp = historyFile() + ".tmp";
  FILE* f = fopen(tmp.c_str(), "wb");
  if (!f) return;
  for (const Heard& h : g_heard)
    fprintf(f, "%lld\t%s\t%s\t%s\t%s\t%d\n", (long long)h.at, clean(h.item.id).c_str(), clean(h.item.title).c_str(),
            clean(h.item.subtitle).c_str(), clean(h.item.thumb).c_str(), h.item.durationSec);
  fclose(f);
  rename(tmp.c_str(), historyFile().c_str());
}

// a title to compare: lower case, letters and digits only, without what's in brackets ("(feat. …)")
std::string plain(const std::string& t) {
  std::string f = fold(t), o;
  int depth = 0;
  for (char ch : f) {
    unsigned char c = (unsigned char)ch;
    if (c == '(' || c == '[') depth++;
    else if ((c == ')' || c == ']') && depth) depth--;
    else if (!depth && (isalnum(c) || c >= 0x80)) o += char(c);
  }
  return o;
}

struct Artist {
  std::string name;
  int plays = 0, songs = 0;
  int64_t last = 0;
  std::set<std::string> titles, albums;  // plain(): what's on the card already
};
// the artists played most (by plays, then by songs on the card when nothing was played yet)
std::vector<Artist> topArtists(size_t most) {
  std::map<std::string, Artist> by;
  for (const Track* t : g_library.songs()) {
    std::vector<std::string> names = t->artists.empty() ? std::vector<std::string>{t->artist} : t->artists;
    for (const std::string& n : names) {
      if (n.empty() || n == "Unknown artist") continue;
      Artist& a = by[fold(n)];
      if (a.name.empty()) a.name = n;
      a.plays += t->plays, a.songs++;
      a.last = std::max(a.last, t->lastPlayed);
      a.titles.insert(plain(t->title));
      if (!t->album.empty()) a.albums.insert(plain(t->album));
    }
  }
  std::vector<Artist> all;
  for (auto& [k, a] : by) all.push_back(std::move(a));
  std::sort(all.begin(), all.end(), [](const Artist& x, const Artist& y) {
    if (x.plays != y.plays) return x.plays > y.plays;
    if (x.last != y.last) return x.last > y.last;
    return x.songs > y.songs;
  });
  if (all.size() > most) all.resize(most);
  return all;
}

// what's being built: the answers as they come, put together when the last one is in
struct Build {
  std::function<void(std::vector<Section>)> done;
  int waiting = 0;
  std::vector<Item> recent, radio;
  std::string radioFrom;
  std::vector<Artist> artists;
  std::vector<std::vector<Item>> albums, top;  // each artist's newest album and single; top songs
  void finish() {
    if (--waiting > 0) return;
    std::vector<Section> out;
    if (!recent.empty()) out.push_back({tr("music.recentlyPlayed"), recent});
    if (radio.size() > 1) out.push_back({tr("music.radioFrom", {{"song", radioFrom}}), radio});
    // New from your artists: each one's newest, then each one's next
    Section fresh{tr("music.newFromArtists"), {}};
    for (size_t round = 0; round < 2; round++)
      for (const std::vector<Item>& a : albums)
        if (round < a.size()) fresh.items.push_back(a[round]);
    if (!fresh.items.empty()) out.push_back(std::move(fresh));
    for (size_t i = 0; i < top.size() && i < kMoreFrom; i++)
      if (top[i].size() >= 2) out.push_back({tr("music.moreFrom", {{"artist", artists[i].name}}), top[i]});
    auto f = done;
    f(std::move(out));
  }
};

std::string str(yyjson_val* o, const char* key) {
  yyjson_val* v = yyjson_obj_get(o, key);
  return yyjson_is_str(v) ? std::string(yyjson_get_str(v)) : std::string();
}

// an artist's page: its newest album and single not on the card, its top songs not on the card
void artistPage(Requests& rq, std::shared_ptr<Build> b, size_t i, const std::string& id) {
  rq.get("/music/artist/" + Api::escape(id), kKeep, [b, i](int status, const std::string& body) {
    SectionsPage page;
    if (status == 200 && parseSections(body, page)) {
      const Artist& a = b->artists[i];
      int albumShelves = 0;
      for (const Section& s : page.sections) {
        if (s.items.empty()) continue;
        const std::string& kind = s.items[0].kind;
        if (kind == "song" && b->top[i].empty()) {
          for (Item it : s.items) {
            if (it.kind != "song" || a.titles.count(plain(it.title))) continue;
            if (it.subtitle.empty()) it.subtitle = a.name;
            b->top[i].push_back(std::move(it));
          }
        } else if (kind == "album" && albumShelves < 2) {  // Albums, then Singles & EPs: the newest first
          albumShelves++;
          for (Item it : s.items) {
            if (it.kind != "album" || a.albums.count(plain(it.title))) continue;
            it.subtitle = it.subtitle.empty() ? a.name : a.name + " \xc2\xb7 " + it.subtitle;  // the year
            b->albums[i].push_back(std::move(it));
            break;
          }
        }
      }
    }
    b->finish();
  });
}

// the artist's page found by its name: the first artist result, only with that very name
void artist(Requests& rq, std::shared_ptr<Build> b, size_t i) {
  const std::string name = b->artists[i].name;
  rq.get("/music/search?type=artist&q=" + Api::escape(name), kKeep, [&rq, b, i, name](int status, const std::string& body) {
    std::string id;
    if (status == 200)
      if (yyjson_doc* d = yyjson_read(body.data(), body.size(), 0)) {
        yyjson_val* first = yyjson_arr_get_first(yyjson_obj_get(yyjson_doc_get_root(d), "items"));
        if (first && str(first, "kind") == "artist" && fold(str(first, "title")) == fold(name)) id = str(first, "id");
        yyjson_doc_free(d);
      }
    if (id.empty()) return b->finish();
    artistPage(rq, b, i, id);
  });
}

void radio(Requests& rq, std::shared_ptr<Build> b, const std::string& id) {
  rq.get("/music/next/" + Api::escape(id), kKeep, [b](int status, const std::string& body) {
    ItemsPage page;
    if (status == 200 && parseItems(body, page))
      for (Item& it : page.items)
        if (it.kind == "song") b->radio.push_back(std::move(it));
    b->finish();
  });
}

}  // namespace

void noteStreamPlayed(const Item& song) {
  if (song.id.empty() || song.kind != "song") return;
  readHistory();
  g_heard.erase(std::remove_if(g_heard.begin(), g_heard.end(), [&](const Heard& h) { return h.item.id == song.id; }), g_heard.end());
  g_heard.insert(g_heard.begin(), Heard{song, nowMs()});
  if (g_heard.size() > kHistory) g_heard.resize(kHistory);
  writeHistory();
}

void forYouSections(Requests& rq, std::function<void(std::vector<Section>)> done) {
  readHistory();
  auto b = std::make_shared<Build>();
  b->done = std::move(done);
  for (const Heard& h : g_heard) b->recent.push_back(h.item);
  b->artists = topArtists(kNewFrom);
  b->albums.assign(b->artists.size(), {});
  b->top.assign(b->artists.size(), {});
  b->waiting = 1 + int(b->artists.size());  // 1: this function's own, released at its end
  // the radio: from the last song heard, streamed or on the card (found on YouTube Music by its name)
  std::vector<const Track*> last = g_library.recentlyPlayed(1);
  int64_t cardAt = last.empty() ? 0 : last[0]->lastPlayed, streamAt = g_heard.empty() ? 0 : g_heard[0].at;
  if (streamAt > 0 && streamAt >= cardAt) {
    b->waiting++;
    b->radioFrom = g_heard[0].item.title;
    radio(rq, b, g_heard[0].item.id);
  } else if (cardAt > 0) {
    b->waiting++;
    const Track* t = last[0];
    b->radioFrom = t->title;
    std::string q = t->title + " " + (t->artists.empty() ? t->artist : t->artists[0]);
    rq.get("/music/search?type=song&q=" + Api::escape(q), kKeep, [&rq, b](int status, const std::string& body) {
      ItemsPage page;
      if (status == 200 && parseItems(body, page) && !page.items.empty() && page.items[0].kind == "song")
        return radio(rq, b, page.items[0].id);
      b->finish();
    });
  }
  for (size_t i = 0; i < b->artists.size(); i++) artist(rq, b, i);
  b->finish();
}

}  // namespace rondo::shell
