// Songs whose tags name several artists one by one (core/tags.h's Tags::artists): read from several
// ARTIST fields (FLAC, Opus) and from an ID3 TPE1 with several values; written that way by writeTags
// (a YouTube Music download), and read back. One field is never split: "Tyler, The Creator" and
// "Twista, Kanye West" written as one ARTIST are one artist.
//   Y=native/third_party/src/yyjson-0.12.0/src; clang -c $Y/yyjson.c -o /tmp/yy.o
//   clang++ -std=c++17 -Dpread64=pread -Dlseek64=lseek -Doff64_t=off_t -I native -I $Y native/core/tag_write.cpp native/core/tags.cpp \
//     native/core/lyrics.cpp native/core/fold.cpp native/core/lang.cpp /tmp/yy.o native/tests/host/artists_test.cpp -o /tmp/at && /tmp/at
// (or tools/native/host-tests.sh, every host test; the written files need ffmpeg on the PATH)
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <string>
#include <vector>

#include "core/tag_write.h"
#include "core/tags.h"

using namespace rondo;

static int failures = 0;
static void check(bool ok, const std::string& what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
}
static std::string join(const std::vector<std::string>& v) {
  std::string out;
  for (const std::string& s : v) out += (out.empty() ? "" : "|") + s;
  return out;
}
static void le32(std::string& s, uint32_t v) {
  for (int i = 0; i < 4; i++) s += char((v >> (8 * i)) & 0xff);
}
static void syncsafe(std::string& s, uint32_t v) {
  for (int i = 3; i >= 0; i--) s += char((v >> (7 * i)) & 0x7f);
}
static std::string dir;
static std::string write(const std::string& name, const std::string& bytes) {
  std::string p = dir + "/" + name;
  FILE* f = fopen(p.c_str(), "wb");
  fwrite(bytes.data(), 1, bytes.size(), f);
  fclose(f);
  return p;
}
// a FLAC file that is only its VORBIS_COMMENT block: enough for readTags
static std::string flacWith(const std::vector<std::string>& comments) {
  std::string body;
  le32(body, 6);
  body += "rondo!";
  le32(body, uint32_t(comments.size()));
  for (const std::string& c : comments) le32(body, uint32_t(c.size())), body += c;
  std::string f = "fLaC";
  f += char(0x80 | 4);
  f += char((body.size() >> 16) & 0xff), f += char((body.size() >> 8) & 0xff), f += char(body.size() & 0xff);
  return f + body;
}
// an MP3 that is only an ID3v2.4 tag with these frames
static std::string id3With(const std::vector<std::pair<std::string, std::string>>& frames) {
  std::string tag;
  for (auto& fr : frames) {
    tag += fr.first;
    syncsafe(tag, uint32_t(fr.second.size()));
    tag += std::string(2, '\0');
    tag += fr.second;
  }
  std::string f = "ID3";
  f += char(4), f += char(0), f += char(0);
  syncsafe(f, uint32_t(tag.size()));
  return f + tag;
}
static std::string utf16le(const std::string& ascii) {
  std::string out = "\xff\xfe";
  for (char c : ascii) out += c, out += '\0';
  return out;
}
static bool run(const std::string& cmd) { return system((cmd + " >/dev/null 2>&1").c_str()) == 0; }

int main() {
  char tmpl[] = "/tmp/rondo-artists-XXXXXX";
  dir = mkdtemp(tmpl);

  // several ARTIST fields: each one
  Tags t = readTags(write("multi.flac", flacWith({"TITLE=Slow Jamz", "ARTIST=Twista", "ARTIST=Kanye West",
                                                    "ARTIST=Jamie Foxx", "ALBUMARTIST=Kanye West"})).c_str());
  check(t.read && join(t.artists) == "Twista|Kanye West|Jamie Foxx", "FLAC, three ARTIST: " + join(t.artists));
  check(t.artist == "Twista, Kanye West, Jamie Foxx", "FLAC: artist shows them all: " + t.artist);
  check(t.albumArtist == "Kanye West" && t.title == "Slow Jamz", "FLAC: the rest as before");
  t = readTags(write("twice.flac", flacWith({"ARTIST=Kanye West", "ARTIST=kanye west", "TITLE=X"})).c_str());
  check(t.artists.empty() && t.artist == "Kanye West", "the same artist twice: one artist: " + t.artist);
  // one field is one artist, whatever it holds
  t = readTags(write("one.flac", flacWith({"TITLE=X", "ARTIST=Twista, Kanye West"})).c_str());
  check(t.artists.empty() && t.artist == "Twista, Kanye West", "one ARTIST with a comma: not split");
  t = readTags(write("tyler.flac", flacWith({"TITLE=X", "ARTIST=Tyler, The Creator", "ARTIST=Kanye West"})).c_str());
  check(join(t.artists) == "Tyler, The Creator|Kanye West", "Tyler, The Creator and Kanye West: " + join(t.artists));
  t = readTags(write("feat.flac", flacWith({"TITLE=X", "ARTIST=Kanye West feat. Ty Dolla $ign"})).c_str());
  check(t.artists.empty() && t.artist == "Kanye West feat. Ty Dolla $ign", "feat. in one field: not split");

  // ID3 TPE1 with several values (UTF-8, Latin-1, UTF-16 with a BOM each)
  t = readTags(write("v24u8.mp3", id3With({{"TIT2", std::string("\x03Slow Jamz", 10)},
                                            {"TPE1", std::string("\x03Twista\0Kanye West\0Jamie Foxx", 29)}}))
                   .c_str());
  check(join(t.artists) == "Twista|Kanye West|Jamie Foxx" && t.title == "Slow Jamz", "ID3 UTF-8 TPE1: " + join(t.artists));
  t = readTags(write("v24l1.mp3", id3With({{"TPE1", std::string("\x00Twista\0Kanye West\0", 19)}})).c_str());
  check(join(t.artists) == "Twista|Kanye West", "ID3 Latin-1 TPE1, a trailing NUL: " + join(t.artists));
  std::string u16 = std::string("\x01", 1) + utf16le("Twista") + std::string(2, '\0') + utf16le("Kanye West");
  t = readTags(write("v24u16.mp3", id3With({{"TPE1", u16}})).c_str());
  check(join(t.artists) == "Twista|Kanye West", "ID3 UTF-16 TPE1: " + join(t.artists));
  t = readTags(write("v24one.mp3", id3With({{"TPE1", std::string("\x03Tyler, The Creator", 19)}})).c_str());
  check(t.artists.empty() && t.artist == "Tyler, The Creator", "ID3 one value: one artist");
  t = readTags(write("v24title.mp3", id3With({{"TIT2", std::string("\x03One\0Two", 8)}})).c_str());
  check(t.title == "One", "TIT2: the first value only: " + t.title);

  // written as a download writes them, then read back
  if (run("ffmpeg -version")) {
    struct Kind {
      const char* name;
      const char* args;
    } kinds[] = {{"song.opus", "-c:a libopus -b:a 32k"}, {"song.flac", "-c:a flac"}, {"song23.mp3", "-c:a libmp3lame -id3v2_version 3"},
                 {"song24.mp3", "-c:a libmp3lame -id3v2_version 4"}, {"song.m4a", "-c:a aac -b:a 64k"}};
    for (const Kind& k : kinds) {
      std::string p = dir + "/" + k.name;
      if (!run("ffmpeg -y -f lavfi -i sine=frequency=440:duration=2 -metadata title=Tone -metadata artist=Tester " +
               std::string(k.args) + " '" + p + "'")) {
        printf("(%s: ffmpeg couldn't make one, skipped)\n", k.name);
        continue;
      }
      TagChanges c;
      c.title = "BACK TO ME";
      c.artists = {"¥$", "Kanye West", "Ty Dolla $ign"};
      c.artist = "¥$, Kanye West, Ty Dolla $ign";
      std::string why = writeTags(p, c);
      check(why.empty(), std::string(k.name) + ": saved" + (why.empty() ? "" : ": " + why));
      Tags r = readTags(p.c_str());
      bool mp4 = std::string(k.name).find(".m4a") != std::string::npos;
      if (mp4)  // MP4 has one ©ART: the artists together
        check(r.artists.empty() && r.artist == "¥$, Kanye West, Ty Dolla $ign", std::string(k.name) + ": one ©ART: " + r.artist);
      else
        check(join(r.artists) == "¥$|Kanye West|Ty Dolla $ign" && r.artist == "¥$, Kanye West, Ty Dolla $ign",
              std::string(k.name) + ": each artist read back: " + join(r.artists));
      check(r.title == "BACK TO ME", std::string(k.name) + ": the title");
      check(run("ffmpeg -v error -xerror -i '" + p + "' -f null -"), std::string(k.name) + ": still plays");
      // written again with one artist: the others go
      TagChanges one;
      one.artist = "Kanye West";
      writeTags(p, one);
      r = readTags(p.c_str());
      check(r.artists.empty() && r.artist == "Kanye West", std::string(k.name) + ": back to one artist: " + r.artist);
      // the album's artists one by one (Watch The Throne): ALBUMARTIST fields, TPE2's values; MP4's aART together
      TagChanges album;
      album.albumArtists = {"JAY-Z", "Kanye West"};
      album.albumArtist = "JAY-Z, Kanye West";
      check(writeTags(p, album).empty(), std::string(k.name) + ": album artists saved");
      r = readTags(p.c_str());
      if (mp4)
        check(r.albumArtists.empty() && r.albumArtist == "JAY-Z, Kanye West", std::string(k.name) + ": one aART: " + r.albumArtist);
      else
        check(join(r.albumArtists) == "JAY-Z|Kanye West" && r.albumArtist == "JAY-Z, Kanye West",
              std::string(k.name) + ": each album artist read back: " + join(r.albumArtists));
      check(r.artist == "Kanye West", std::string(k.name) + ": the artist kept: " + r.artist);
      check(run("ffmpeg -v error -xerror -i '" + p + "' -f null -"), std::string(k.name) + ": still plays with them");
      TagChanges oneAlbum;
      oneAlbum.albumArtist = "JAY-Z & Kanye West";
      writeTags(p, oneAlbum);
      r = readTags(p.c_str());
      check(r.albumArtists.empty() && r.albumArtist == "JAY-Z & Kanye West", std::string(k.name) + ": back to one album artist: " + r.albumArtist);
    }
  } else {
    printf("(no ffmpeg: the written files skipped)\n");
  }

  run("rm -rf '" + dir + "'");
  printf("%d failed\n", failures);
  return failures ? 1 : 0;
}
