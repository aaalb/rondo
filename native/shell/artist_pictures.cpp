#include "artist_pictures.h"

#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include <deque>
#include <unordered_map>

#include <yyjson.h>

#include "../core/api.h"
#include "../core/fold.h"
#include "../core/organize.h"
#include "app.h"
#include "file_ops.h"

namespace rondo::shell {
namespace {

enum class State { Unknown, Have, Missing, Queued, Asking, NotFound };
struct Known {
  State state = State::Unknown;
  std::string path;  // Have: the file
};
std::unordered_map<std::string, Known> g_known;  // by fold(name)
std::deque<std::string> g_queue;                 // names waiting for YouTube Music
bool g_busy = false;

bool exists(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
}
std::string fileBase(const std::string& name) { return artistPicturesDir() + "/" + cardName(name); }

Known& look(const std::string& name) {
  Known& k = g_known[fold(name)];
  if (k.state == State::Unknown || k.state == State::Missing || k.state == State::NotFound) {
    // a picture put there by hand since: it counts at once
    for (const char* ext : {".jpg", ".png"})
      if (exists(fileBase(name) + ext)) {
        k.state = State::Have, k.path = fileBase(name) + ext;
        return k;
      }
    if (k.state == State::Unknown) k.state = State::Missing;
  }
  return k;
}

std::string str(yyjson_val* o, const char* key) {
  yyjson_val* v = yyjson_obj_get(o, key);
  return yyjson_is_str(v) ? std::string(yyjson_get_str(v)) : std::string();
}

void next();

void done(const std::string& name, State s, const std::string& path = "") {
  Known& k = g_known[fold(name)];
  k.state = s, k.path = path;
  g_busy = false;
  next();
}

void next() {
  if (g_busy) return;
  while (!g_queue.empty()) {
    std::string name = g_queue.front();
    g_queue.pop_front();
    Known& k = g_known[fold(name)];
    if (k.state != State::Queued) continue;
    if (!g_app->status().online) {  // no Wi-Fi: asked again the next time the list opens
      k.state = State::Missing;
      continue;
    }
    k.state = State::Asking;
    g_busy = true;
    g_core.get("/music/search?q=" + Api::escape(name) + "&type=artist", 0, [name](int status, const std::string& body) {
      if (status == 0) return done(name, State::Missing);  // no connection: another time
      std::string thumb;
      if (status == 200)
        if (yyjson_doc* d = yyjson_read(body.data(), body.size(), 0)) {
          yyjson_val* items = yyjson_obj_get(yyjson_doc_get_root(d), "items");
          size_t i, n;
          yyjson_val* it;
          // the first artist result, only when it has the very name (no guessing at a lookalike)
          bool first = true;
          yyjson_arr_foreach(items, i, n, it) {
            if (!first || str(it, "kind") != "artist") continue;
            first = false;
            if (fold(str(it, "title")) == fold(name)) thumb = str(it, "thumb");
          }
          yyjson_doc_free(d);
        }
      if (thumb.empty()) return done(name, State::NotFound);
      mkdir(artistPicturesDir().c_str(), 0775);
      std::string file = fileBase(name) + ".jpg", part = artistPicturesDir() + "/." + cardName(name) + ".part";
      // a square as big as /thumb gives one (the list draws it small; Cover Flow and the dashboard may not)
      std::string url = thumb + (thumb.find('?') == std::string::npos ? "?" : "&") + "w=544&h=544";
      g_core.save(url, part, [name, file, part](int status, const std::string&) {
        if (status == 200 && exists(part) && rename(part.c_str(), file.c_str()) == 0) return done(name, State::Have, file);
        unlink(part.c_str());
        done(name, status == 0 ? State::Missing : State::NotFound);
      });
    });
    return;
  }
}

}  // namespace

std::string artistPicturesDir() { return std::string(files::kRoots[0]) + "/Music/Artists"; }

std::string artistPicture(const std::string& name) {
  if (name.empty() || name == "Unknown artist") return "";
  Known& k = look(name);
  if (k.state == State::Have) {
    if (exists(k.path)) return k.path;
    k.state = State::Missing;  // deleted from the card
  }
  return "";
}

void artistPicturesWant(const std::vector<std::string>& names) {
  for (const std::string& name : names) {
    if (name.empty() || name == "Unknown artist") continue;
    Known& k = look(name);
    if (k.state != State::Missing) continue;  // there, asked already, or not on YouTube Music
    k.state = State::Queued;
    g_queue.push_back(name);
  }
  next();
}

}  // namespace rondo::shell
