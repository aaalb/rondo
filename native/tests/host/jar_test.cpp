// core/jar.h on the Mac: a zip read in place (stored and deflated entries, a comment after the end
// record, names matched loosely, damaged data refused) and a game's names and icons from its manifest.
//   clang++ -std=c++17 -I native native/core/jar.cpp native/tests/host/jar_test.cpp -lz
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

#include <string>
#include <vector>

#include "core/jar.h"

using namespace rondo;

static int failures = 0;
#define CHECK(cond)                                                      \
  do {                                                                   \
    if (!(cond)) {                                                       \
      fprintf(stderr, "%s:%d: FAILED: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                        \
    }                                                                    \
  } while (0)

static void put16(std::string& s, unsigned v) { s += char(v & 0xff), s += char(v >> 8 & 0xff); }
static void put32(std::string& s, uint32_t v) { put16(s, v & 0xffff), put16(s, v >> 16); }

struct File {
  std::string name, data;
  bool deflate = false;
};

// A zip as Java's jar tool writes one, or close enough: local headers, the data, a central directory
static std::string makeZip(const std::vector<File>& files, const std::string& comment = "") {
  std::string out, dir;
  for (const File& f : files) {
    std::string stored = f.data;
    int method = 0;
    if (f.deflate) {
      z_stream zs;
      memset(&zs, 0, sizeof(zs));
      deflateInit2(&zs, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
      std::string buf(f.data.size() + 64, 0);
      zs.next_in = (Bytef*)f.data.data(), zs.avail_in = uInt(f.data.size());
      zs.next_out = (Bytef*)&buf[0], zs.avail_out = uInt(buf.size());
      deflate(&zs, Z_FINISH);
      buf.resize(zs.total_out);
      deflateEnd(&zs);
      stored = buf, method = 8;
    }
    uint32_t crc = uint32_t(crc32(0, (const Bytef*)f.data.data(), uInt(f.data.size())));
    uint32_t offset = uint32_t(out.size());
    put32(out, 0x04034b50), put16(out, 20), put16(out, 0), put16(out, method), put32(out, 0), put32(out, crc);
    put32(out, uint32_t(stored.size())), put32(out, uint32_t(f.data.size())), put16(out, uint32_t(f.name.size())), put16(out, 0);
    out += f.name, out += stored;
    put32(dir, 0x02014b50), put16(dir, 20), put16(dir, 20), put16(dir, 0), put16(dir, method), put32(dir, 0), put32(dir, crc);
    put32(dir, uint32_t(stored.size())), put32(dir, uint32_t(f.data.size())), put16(dir, uint32_t(f.name.size()));
    put16(dir, 0), put16(dir, 0), put16(dir, 0), put16(dir, 0), put32(dir, 0), put32(dir, offset);
    dir += f.name;
  }
  uint32_t at = uint32_t(out.size());
  out += dir;
  put32(out, 0x06054b50), put16(out, 0), put16(out, 0), put16(out, uint32_t(files.size())), put16(out, uint32_t(files.size()));
  put32(out, uint32_t(dir.size())), put32(out, at), put16(out, uint32_t(comment.size()));
  out += comment;
  return out;
}

static std::string tempFile(const std::string& content) {
  char path[] = "/tmp/jar_test_XXXXXX";
  int fd = mkstemp(path);
  if (fd < 0) return "";
  if (write(fd, content.data(), content.size()) != ssize_t(content.size())) return "";
  close(fd);
  return path;
}

int main() {
  // ---- a zip ----
  std::string big;
  for (int i = 0; i < 5000; i++) big += "line " + std::to_string(i) + " of a long, repetitive manifest\n";
  std::string zipData = makeZip({{"META-INF/MANIFEST.MF", "Manifest-Version: 1.0\r\n", true},
                                 {"icon.png", "\x89PNG\r\n\x1a\n-----", false},
                                 {"res/Big.txt", big, true},
                                 {"Res/Mixed.CASE", "ok", false}},
                                "a comment after the end record");
  std::string path = tempFile(zipData);
  Zip z;
  CHECK(z.open(path));
  std::string s;
  CHECK(z.read("META-INF/MANIFEST.MF", 4096, s) && s == "Manifest-Version: 1.0\r\n");
  CHECK(z.read("icon.png", 4096, s) && s == "\x89PNG\r\n\x1a\n-----");
  CHECK(z.read("/icon.png", 4096, s) && s == "\x89PNG\r\n\x1a\n-----");  // a leading slash doesn't count
  CHECK(z.read("ICON.PNG", 4096, s) && s == "\x89PNG\r\n\x1a\n-----");   // nor does case, when the name has no exact match
  CHECK(z.read("res/mixed.case", 4096, s) && s == "ok");
  CHECK(!z.read("missing.png", 4096, s) && s.empty());
  CHECK(!z.has("res"));
  CHECK(z.has("res/Big.txt"));
  // longer than a window (16 KB), inflated in pieces, and in the right order
  CHECK(big.size() > 100000);
  CHECK(z.read("res/Big.txt", 1 << 20, s) && s == big);
  CHECK(!z.read("res/Big.txt", 4096, s));  // over the limit: refused before it is read
  std::string got;
  CHECK(z.extract("res/Big.txt", 1 << 20, [&](const uint8_t* p, size_t n) {
    got.append((const char*)p, n);
    return true;
  }));
  CHECK(got == big);
  int pieces = 0;
  CHECK(!z.extract("res/Big.txt", 1 << 20, [&](const uint8_t*, size_t) { return ++pieces < 2; }));  // the sink stops it
  unlink(path.c_str());

  // not a zip, too short, an end record with nothing behind it
  path = tempFile("this is not a zip file at all, only some text that is long enough to be read");
  CHECK(!z.open(path));
  unlink(path.c_str());
  path = tempFile("PK");
  CHECK(!z.open(path));
  unlink(path.c_str());
  CHECK(!z.open("/tmp/jar_test_no_such_file"));
  // a zip with no entries
  path = tempFile(makeZip({}));
  CHECK(z.open(path) && !z.has("a"));
  unlink(path.c_str());

  // damaged: a deflated entry whose data is cut short, and one that claims to be shorter than it is
  {
    std::string good = makeZip({{"a.txt", big, true}});
    std::string cut = good;
    // shrink the stored size in the central directory: the stream then ends before it should
    size_t cd = cut.rfind("PK\x01\x02");
    uint32_t cs = uint32_t(uint8_t(cut[cd + 20])) | uint32_t(uint8_t(cut[cd + 21])) << 8 | uint32_t(uint8_t(cut[cd + 22])) << 16;
    cs /= 2;
    cut[cd + 20] = char(cs & 0xff), cut[cd + 21] = char(cs >> 8 & 0xff), cut[cd + 22] = char(cs >> 16 & 0xff);
    path = tempFile(cut);
    CHECK(z.open(path) && !z.read("a.txt", 1 << 20, s));
    unlink(path.c_str());
    // the size it says is smaller than what inflates: refused, not truncated
    std::string lie = good;
    uint32_t us = 1000;
    lie[cd + 24] = char(us & 0xff), lie[cd + 25] = char(us >> 8 & 0xff), lie[cd + 26] = 0, lie[cd + 27] = 0;
    path = tempFile(lie);
    CHECK(z.open(path) && !z.read("a.txt", 1 << 20, s));
    unlink(path.c_str());
  }

  // ---- the manifest ----
  Attributes a = manifestAttributes("\xEF\xBB\xBFManifest-Version: 1.0\r\nMIDlet-Name: Rondo\r\n Test\r\nmidlet-vendor:  Rondo\r\n\r\n"
                                    "Name: Other\r\nMIDlet-Name: from a later section\r\n");
  CHECK(attribute(a, "Manifest-Version") == "1.0");
  CHECK(attribute(a, "MIDlet-Name") == "RondoTest");  // a continuation line joins without its first space
  CHECK(attribute(a, "MIDLET-VENDOR") == "Rondo");
  CHECK(attribute(a, "Name").empty());  // only the first section
  CHECK(attribute(manifestAttributes("A: 1\nB: 2\rC: 3"), "C") == "3");  // LF, CR and no last line end
  CHECK(manifestAttributes("").empty());
  CHECK(manifestAttributes("\n\nA: 1\n").size() == 1);  // blank lines before the first attribute
  CHECK(attribute(manifestAttributes("no colon here\nA: 1\n"), "A") == "1");

  // ---- a game ----
  auto game = [&](const std::string& manifest, bool icon, std::vector<Midlet>& out) {
    std::vector<File> files = {{"META-INF/MANIFEST.MF", manifest, true}};
    if (icon) files.push_back({"icon.png", "\x89PNG\r\n\x1a\n", false});
    std::string p = tempFile(makeZip(files));
    Zip zip;
    bool ok = zip.open(p) && readMidlets(zip, "/g/" + p, out);
    unlink(p.c_str());
    return ok;
  };
  std::vector<Midlet> m;
  CHECK(game("Manifest-Version: 1.0\r\nMIDlet-Name: Hop\r\nMIDlet-Vendor: Me\r\nMIDlet-Version: 1.2.3\r\n"
             "MIDlet-1: Hop Game, /icon.png, com.me.Hop\r\n", true, m));
  CHECK(m.size() == 1);
  CHECK(m[0].name == "Hop");  // one MIDlet: the suite's name, as a phone lists it
  CHECK(m[0].vendor == "Me" && m[0].version == "1.2.3");
  CHECK(m[0].icon == "/icon.png" && m[0].className == "com.me.Hop" && m[0].number == 1);
  // no suite name: the MIDlet's own
  CHECK(game("MIDlet-1: Hop Game, icon.png, com.me.Hop\n", true, m) && m[0].name == "Hop Game" && m[0].icon == "icon.png");
  // an icon the jar doesn't have is none; so is a left-out one, and the suite's icon stands in
  CHECK(game("MIDlet-Name: Hop\nMIDlet-1: Hop, /nothing.png, com.me.Hop\n", true, m) && m[0].icon.empty());
  CHECK(game("MIDlet-Name: Hop\nMIDlet-1: Hop,, com.me.Hop\n", true, m) && m[0].icon.empty());
  CHECK(game("MIDlet-Name: Hop\nMIDlet-Icon: /icon.png\nMIDlet-1: Hop,, com.me.Hop\n", true, m) && m[0].icon == "/icon.png");
  CHECK(game("MIDlet-Name: Hop\nMIDlet-1: Hop\n", false, m) && m[0].className.empty());  // a manifest that stops early
  // several: each under its own name
  CHECK(game("MIDlet-Name: Pack\nMIDlet-1: One, icon.png, a.One\nMIDlet-2: Two, , a.Two\nMIDlet-3: Three, icon.png, a.Three\n", true, m));
  CHECK(m.size() == 3 && m[0].name == "One" && m[1].name == "Two" && m[2].name == "Three");
  CHECK(m[1].icon.empty() && m[2].icon == "icon.png" && m[1].suite == "Pack" && m[1].number == 2);
  // the edition a phone came with names the phone's maker: a Gameloft game is known by its class
  CHECK(game("MIDlet-Name: Dig\nMIDlet-Vendor: Nokia\nMIDlet-1: Dig, /icon.png, GloftDIGG\n", true, m) && m[0].vendor == "Gameloft");
  CHECK(game("MIDlet-Name: Dig\nMIDlet-1: Dig, /icon.png, a.b.GloftDIGG\n", true, m) && m[0].vendor == "Gameloft");
  CHECK(game("MIDlet-Name: Dig\nMIDlet-Vendor: Gameloft SA\nMIDlet-1: Dig, /icon.png, GloftDIGG\n", true, m) && m[0].vendor == "Gameloft SA");
  CHECK(game("MIDlet-Name: Dig\nMIDlet-Vendor: Nokia\nMIDlet-1: Dig, /icon.png, Gloft.Dig\n", true, m) && m[0].vendor == "Nokia");
  CHECK(game("MIDlet-Name: Dig\nMIDlet-Vendor: Nokia\nMIDlet-1: Dig, /icon.png, com.nokia.Dig\n", true, m) && m[0].vendor == "Nokia");
  // not a game: no MIDlet-1, or no manifest at all
  CHECK(!game("Manifest-Version: 1.0\nMIDlet-Name: Hop\n", true, m) && m.empty());
  {
    std::string p = tempFile(makeZip({{"icon.png", "x", false}}));
    Zip zip;
    std::vector<Midlet> none;
    CHECK(zip.open(p) && !readMidlets(zip, p, none));
    unlink(p.c_str());
  }

  if (failures) {
    fprintf(stderr, "%d failed\n", failures);
    return 1;
  }
  printf("jar_test: ok\n");
  return 0;
}
