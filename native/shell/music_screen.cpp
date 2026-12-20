// YouTube Music (MusicScreen.kt in 1.0.x, MusicHome.dc.html): the logo, the pill tabs and the search
// button, a background tinted by the selected artwork, the mini player. Home is shelves since 3.0.3, as
// the app's home is: each section a titled row of covers (shelves.h), Downloads above them; Library is
// a list. Home goes a section a click (center opens one); its first rows lead to the search, Downloads,
// Library (signed in) and Podcasts, each a page of its own (the pills of before are gone).
#include <math.h>

#include "../core/api.h"
#include "for_you.h"
#include "music_list.h"
#include "podcasts.h"

namespace rondo::shell {
namespace {

constexpr Color white = 0xffffffff;

// one of Home's sections, opened: its songs, albums, playlists… as a list
class SectionScreen : public MusicListScreen {
 public:
  SectionScreen(const std::string& title, const std::vector<Item>& items) : MusicListScreen(title) {
    auto all = std::make_shared<const std::vector<Item>>(items);
    list_.setRows(musicRows(*all, [all] { return *all; }));
  }
  bool waitsForContent() const override { return false; }
};

class MusicScreen : public TabbedListScreen {
 public:
  // tab: Home (0), or the Library or Podcasts it opens as a page of its own (no pills any more: Home's
  // rows lead to them, and to the search)
  explicit MusicScreen(int tab = 0) : TabbedListScreen("YouTube Music"), page_(tab) {
    tabs_ = wantedTabs();
    shelves_.compact = true;  // a section a click, center opens it
    list_.onNearEnd = [this] { more(); };
    shelves_.onNearEnd = [this] { more(); };
    load(tab);
  }
  void draw(Env& e, float w, float h) override {
    now_ = e.now;
    // the selected card's or row's artwork, also while the pills have the focus (RowList.selectedEntry() in 1.0.x)
    bool shelves = showingShelves();
    if (shelves) {
      const Card* c = shelves_.selected();
      ambient_.follow(e, c ? c->thumb : "", c ? shelves_.artW(*c) : 0, c ? shelves_.artH() : 0);
    } else {
      const Row* sel = list_.selectedRow();
      ambient_.follow(e, sel ? sel->thumb : "", e.dp(34));
    }
    ambient_.draw(e, {0, 0, w, h});
    header(e, w, h);
    float top = float(e.dp(31));
    bool mini = miniPlayerShown();
    float bottom = mini ? float(e.dp(kMiniPlayer)) : 0;
    if (shelves) {
      shelves_.layout(e, w, h - top - bottom);
      shelves_.draw(e, 0, top);
    } else {
      list_.layout(e, w, h - top - bottom);
      list_.draw(e, 0, top);
    }
    if (mini) miniPlayer(e, {0, h - bottom, w, bottom});
    e.c.layer(0);
  }
  bool step(float dt) override { return TabbedListScreen::step(dt) | shelves_.step(dt); }
  // Home's shelves take the wheel; up past the first card, the pills do
  bool onAction(Action a, int steps) override {
    if (focused_ < 0 && showingShelves()) {
      switch (a) {
        case Action::Down: return shelves_.down(steps);
        case Action::Up: shelves_.up(steps); return true;
        case Action::Select: return shelves_.select();
        case Action::LongSelect: return shelves_.longSelect();
        default: return TabbedListScreen::onAction(a, steps);
      }
    }
    bool used = TabbedListScreen::onAction(a, steps);
    if (focused_ < 0) shelves_.active = true;  // a pill chosen: the page has the wheel again
    return used;
  }

 private:
  // Library only when the source has an account (Accounts.kt); signed out it's Home, Podcasts (their
  // search and the card's episodes) and search
  std::vector<std::string> wantedTabs() const override {
    std::vector<std::string> t{tr("music.home")};
    if (g_prefs.accountMusic) t.push_back(tr("common.library"));
    t.push_back(tr("music.podcasts"));
    return t;
  }
  bool podcastsTab(int tab) const { return tab >= 0 && tab < int(tabs_.size()) && tabs_[size_t(tab)] == tr("music.podcasts"); }
  // on the Podcasts pill the search finds shows and episodes
  void openSearch() override { g_app->push(podcastsTab(active_) ? makePodcastSearch() : makeMusicSearch()); }
  // the Podcasts pill's rows again (what's on the card, Continue listening, Up next), its list as it came
  void podcastRows(bool keep) {
    // the same row stays selected when rows came or went above it (Continue listening, Episodes up next)
    std::string was = keep && list_.selectedRow() ? list_.selectedRow()->title : "";
    // the search first (it was the round button's)
    Row find;
    find.title = tr("podcasts.searchTitle"), find.tile = &tiles::search, find.chevron = true;
    find.onSelect = [] { g_app->push(makePodcastSearch()); };
    std::vector<Row> all{find};
    for (Row& r : podcastsTabRows(g_prefs.accountMusic, podStatus_, podBody_, podProblem_, [this] { load(active_); })) all.push_back(std::move(r));
    list_.setRows(std::move(all), keep);
    if (was.empty()) return;
    const std::vector<Row>& rows = list_.rows();
    for (size_t i = 0; i < rows.size(); i++)
      if (!rows[i].header && rows[i].enabled && rows[i].title == was) return list_.selectIndex(int(i));
  }
  // Home's Downloads says what's on the card now (a download made since it loaded)
  void onShow() override {
    if (podcastsTab(active_) && podLoaded_) podcastRows(true);
    const std::vector<Shelf>& all = shelves_.shelves();
    for (size_t i = 0; i < all.size(); i++) {
      if (!all[i].banner || all[i].cards.empty() || all[i].cards[0].tile != &tiles::downloads) continue;
      Shelf now = downloadsShelf();
      if (now.cards[0].subtitle == all[i].cards[0].subtitle) return;
      std::vector<Shelf> copy = all;
      copy[i] = now;
      shelves_.setShelves(std::move(copy), true);
      return;
    }
  }
  bool showingShelves() const { return active_ == 0 && !shelves_.empty(); }
  // Home's first row: the search (the round button above does it too, a turn further)
  static Shelf searchShelf() {
    Shelf s;
    s.banner = true;
    Card c;
    c.title = tr("music.searchMusic"), c.tile = &tiles::search;
    c.onSelect = [] { g_app->push(makeMusicSearch()); };
    s.cards.push_back(std::move(c));
    return s;
  }
  // a row leading to Library or Podcasts, a page of their own
  Shelf pageShelf(const std::string& name, const Tile* tile) {
    Shelf s;
    s.banner = true;
    Card c;
    c.title = name, c.tile = tile;
    int tab = int(std::find(tabs_.begin(), tabs_.end(), name) - tabs_.begin());
    c.onSelect = [tab] { g_app->push(std::unique_ptr<Screen>(new MusicScreen(tab))); };
    s.cards.push_back(std::move(c));
    return s;
  }
  // Home's rows before the sections: Search, Downloads, Library (signed in), Podcasts
  std::vector<Shelf> topShelves() {
    std::vector<Shelf> out{searchShelf(), downloadsShelf()};
    if (g_prefs.accountMusic) out.push_back(pageShelf(tr("common.library"), &tiles::playlists));
    out.push_back(pageShelf(tr("music.podcasts"), &tiles::podcasts));
    return out;
  }
  static Shelf downloadsShelf() {
    Row r = musicDownloadsRow();
    Shelf s;
    s.banner = true;
    Card c;
    c.title = r.title, c.subtitle = r.subtitle, c.tile = r.tile, c.onSelect = r.onSelect;
    s.cards.push_back(std::move(c));
    return s;
  }
  // the sections as shelves, each card's queue its own section (as musicRows' default)
  std::vector<Shelf> sectionShelves(const std::vector<Section>& sections) {
    std::vector<Shelf> out;
    for (const Section& s : sections) {
      if (s.items.empty()) continue;
      for (const Item& it : s.items) items_.push_back(it);
      auto section = std::make_shared<const std::vector<Item>>(s.items);
      Shelf sh;
      sh.title = s.title;
      sh.cards = musicCards(s.items, [section] { return *section; });
      std::string title = s.title;
      sh.onOpen = [title, section] { g_app->push(std::unique_ptr<Screen>(new SectionScreen(title, *section))); };
      out.push_back(std::move(sh));
    }
    return out;
  }
  // the header: the logo, "Music" (or the page's name), the status icons. No pills: Home's rows lead
  // to Library, Podcasts and the search
  void header(Env& e, float w, float h) {
    int H = e.dp(31);
    float x = float(e.dp(10));
    e.c.layer(4);
    int logo = e.dp(18);
    e.icons.musicLogo(e.c, {x, float((H - logo) / 2), float(logo), float(logo)});
    x += logo + e.dp(6);
    Label name = label(e, page_ == 0 ? std::string("Music") : tabs_[size_t(std::min<int>(page_, int(tabs_.size()) - 1))], 15, true);
    drawLabel(e, name, x, float((H - name.h) / 2), white);
    x += name.w + e.dp(10);
    statusIconsFit(e, x, w - e.dp(10), H, e.p.darkMuted, false);
    (void)h;
  }
  void load(int tab) override {
    active_ = tab;
    requests_.cancelAll();
    forYouRequests_.cancelAll();
    items_.clear();
    // the sections from what's played here (for_you.h), after the rows on top: signed out only (signed
    // in, YouTube Music's own Home is the account's)
    if (tab == 0 && !g_prefs.accountMusic) {
      homeShown_ = false, forYou_.clear();
      forYouSections(forYouRequests_, [this](std::vector<Section> sections) {
        std::vector<Shelf> mine = sectionShelves(sections);
        if (homeShown_) shelves_.insertShelves(int(topShelves().size()), std::move(mine));
        else forYou_ = std::move(mine);
      });
    }
    next_.clear();
    loading_ = false;
    list_.setMessage(tr("common.loading"));
    shelves_.clear();
    shelves_.active = focused_ < 0;
    podLoaded_ = false;
    if (podcastsTab(tab) && !g_prefs.accountMusic) {  // signed out: what the card has, and the search
      podStatus_ = 0, podBody_.clear(), podProblem_.clear(), podLoaded_ = true;
      return podcastRows(false);
    }
    // Home with the podcasts on its shelves as such (a server before them answers as it always did)
    std::string path = tab == 0 ? "/music/home?podcasts=1" : podcastsTab(tab) ? "/music/podcasts" : "/music/library";
    std::string name = tabs_[size_t(tab)];
    requests_.get(path, podcastsTab(tab) ? podcastCacheMs() : 120000, [this, tab, path, name](int status, const std::string& body) {
      if (tab != active_) return;
      if (podcastsTab(tab)) {
        podStatus_ = status, podBody_ = status == 200 ? body : "", podLoaded_ = true;
        podProblem_ = offlineOr(tr("music.cantLoadTab", {{"tab", name}, {"problem", httpProblem(status, path)}}));
        return podcastRows(false);
      }
      if (status != 200) {
        std::string problem = offlineOr(tr("music.cantLoadTab", {{"tab", name}, {"problem", httpProblem(status, path)}}));
        if (tab != 0) return list_.setMessage(problem);
        // Home offline: its Downloads still there, to play what's on the card
        Shelf msg;
        msg.banner = true;
        Card c;
        c.title = problem, c.subtitle = tr("music.centerTriesAgain"), c.tile = &tiles::rescan;
        c.onSelect = [this] { load(0); };
        msg.cards.push_back(std::move(c));
        std::vector<Shelf> shelves = topShelves();
        for (Shelf& m : forYou_) shelves.push_back(std::move(m));
        forYou_.clear();
        shelves.push_back(std::move(msg));
        shelves_.setShelves(std::move(shelves));
        homeShown_ = true;
        return;
      }
      if (tab == 0) {
        SectionsPage page;
        parseSections(body, page);
        // Search, Downloads, yours (when they're in already), then YouTube Music's own
        std::vector<Shelf> shelves = topShelves();
        for (Shelf& m : forYou_) shelves.push_back(std::move(m));
        forYou_.clear();
        for (Shelf& s : sectionShelves(page.sections)) shelves.push_back(std::move(s));
        shelves_.setShelves(std::move(shelves));
        homeShown_ = true;
        list_.setMessage("");
        next_ = page.next;
      } else {
        ItemsPage page;  // {playlists: [...]}: the same shape as a page of items
        parseItems(replaceKey(body, "\"playlists\"", "\"items\""), page);
        Row h;
        h.header = true;
        h.title = tr("common.playlists");
        std::vector<Row> rows{h};
        items_ = page.items;
        for (Row& r : musicRows(page.items, [this] { return items_; })) rows.push_back(std::move(r));
        list_.setRows(std::move(rows));
      }
    });
  }
  static std::string replaceKey(std::string s, const std::string& from, const std::string& to) {
    size_t at = s.find(from);
    if (at != std::string::npos) s.replace(at, from.size(), to);
    return s;
  }
  // Pager: the next page of Home, when the selection is 5 rows from the end; a page that fails is
  // tried again on the next turn; an expired token (410) ends the list
  void more() {
    if (active_ != 0 || next_.empty() || loading_) return;
    // (Home's next page comes as shelves: shelves_.onNearEnd)
    loading_ = true;
    std::string path = "/music/home?podcasts=1&next=" + Api::escape(next_);
    requests_.get(path, 0, [this](int status, const std::string& body) {
      loading_ = false;
      if (status == 410) next_.clear();
      if (status != 200) return;
      SectionsPage page;
      parseSections(body, page);
      next_ = page.next;
      shelves_.appendShelves(sectionShelves(page.sections));
    });
  }

  int podStatus_ = 0;  // the Podcasts pill's GET /music/podcasts: its answer, kept to build its rows again
  std::string podBody_, podProblem_;
  bool podLoaded_ = false;
  std::vector<Item> items_;        // what is loaded so far: the queue around a chosen song
  ShelfView shelves_;              // Home
  std::string next_;
  bool loading_ = false;
  int page_ = 0;  // the tab this screen shows (Home: 0)
  std::vector<Shelf> forYou_;  // Home's own sections, come before YouTube Music's
  bool homeShown_ = false;
  Requests requests_, forYouRequests_;
};

}  // namespace

std::unique_ptr<Screen> makeMusic() { return std::unique_ptr<Screen>(new MusicScreen()); }

}  // namespace rondo::shell
