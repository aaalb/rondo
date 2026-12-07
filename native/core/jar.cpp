#include "jar.h"

#include <fcntl.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include <algorithm>

namespace rondo {

namespace {

uint32_t u16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
uint32_t u32(const uint8_t* p) { return u16(p) | u16(p + 2) << 16; }

// "/icon.png" and "icon.png" are one name
std::string bare(const std::string& s) {
  size_t i = 0;
  while (i < s.size() && s[i] == '/') i++;
  return s.substr(i);
}

}  // namespace

Zip::~Zip() {
  if (fd_ >= 0) close(fd_);
}

const uint8_t* Zip::bytes(uint64_t off, size_t len, bool tail) {
  if (len > sizeof(window_) || off + len > size_) return nullptr;
  if (have_ == 0 || off < base_ || off + len > base_ + have_) {
    uint64_t from = tail ? (off + len > sizeof(window_) ? off + len - sizeof(window_) : 0) : off;
    size_t want = size_t(std::min<uint64_t>(sizeof(window_), size_ - from));
    ssize_t n = pread(fd_, window_, want, off_t(from));
    if (n < ssize_t(len)) {
      have_ = 0;
      return nullptr;
    }
    base_ = from;
    have_ = size_t(n);
  }
  return window_ + (off - base_);
}

bool Zip::open(const std::string& path) {
  if (fd_ >= 0) close(fd_), fd_ = -1;
  have_ = 0;
  fd_ = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd_ < 0) return false;
  struct stat st;
  if (fstat(fd_, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 22 || st.st_size > (512 << 20)) return false;
  size_ = uint64_t(st.st_size);
  // the end record: 22 bytes and a comment of up to 64 KB, found by scanning back from the end
  for (uint64_t p = size_ - 22, stop = size_ > 22 + 65535 ? size_ - 22 - 65535 : 0;; p--) {
    const uint8_t* b = bytes(p, 22, true);
    if (b && u32(b) == 0x06054b50) {
      uint32_t entries = u16(b + 10);
      dirSize_ = u32(b + 12);
      dirOffset_ = u32(b + 16);
      if (entries == 0xffff || dirSize_ == 0xffffffffu || dirOffset_ == 0xffffffffu) return false;  // zip64
      count_ = entries;
      return dirOffset_ + dirSize_ <= size_;
    }
    if (p == stop) return false;
  }
}

bool Zip::find(const std::string& name, Entry& out) {
  std::string want = bare(name);
  bool exact = false, loose = false;
  Entry looseEntry;
  uint64_t pos = dirOffset_, end = dirOffset_ + dirSize_;
  for (uint32_t i = 0; i < count_ && pos + 46 <= end; i++) {
    const uint8_t* h = bytes(pos, 46);
    if (!h || u32(h) != 0x02014b50) return false;
    Entry e;
    e.flags = u16(h + 8), e.method = u16(h + 10), e.csize = u32(h + 20), e.usize = u32(h + 24), e.offset = u32(h + 42);
    size_t n = u16(h + 28), skip = 46 + n + u16(h + 30) + u16(h + 32);
    if (n > 0 && n <= 1024) {
      const uint8_t* nm = bytes(pos + 46, n);
      if (!nm) return false;
      std::string have = bare(std::string(reinterpret_cast<const char*>(nm), n));
      if (have == want) {
        out = e;
        exact = true;
        break;
      }
      if (!loose && have.size() == want.size() && !strcasecmp(have.c_str(), want.c_str())) loose = true, looseEntry = e;
    }
    pos += skip;
  }
  if (!exact && loose) out = looseEntry, exact = true;
  return exact;
}

bool Zip::has(const std::string& name) {
  Entry e;
  return find(name, e);
}

bool Zip::extract(const std::string& name, size_t maxBytes, const std::function<bool(const uint8_t*, size_t)>& sink) {
  Entry e;
  if (!find(name, e) || (e.flags & 1) || e.usize > maxBytes) return false;
  if (e.method != 0 && e.method != 8) return false;
  const uint8_t* h = bytes(e.offset, 30);
  if (!h || u32(h) != 0x04034b50) return false;
  uint64_t at = uint64_t(e.offset) + 30 + u16(h + 26) + u16(h + 28);
  if (at + e.csize > size_) return false;
  const size_t chunk = sizeof(window_);
  if (e.method == 0) {
    if (e.csize != e.usize) return false;
    for (uint32_t done = 0; done < e.csize;) {
      size_t n = std::min<uint32_t>(uint32_t(chunk), e.csize - done);
      const uint8_t* p = bytes(at + done, n);
      if (!p || !sink(p, n)) return false;
      done += uint32_t(n);
    }
    return true;
  }
  z_stream zs;
  memset(&zs, 0, sizeof(zs));
  if (inflateInit2(&zs, -15) != Z_OK) return false;  // raw deflate: a zip keeps no zlib header
  uint8_t out[16384];
  uint32_t in = 0;
  uint64_t produced = 0;
  int rc = Z_OK;
  bool ok = true;
  while (ok && rc != Z_STREAM_END) {
    if (zs.avail_in == 0) {
      size_t n = std::min<uint32_t>(uint32_t(chunk), e.csize - in);
      if (n == 0) {
        ok = false;  // the data ends before the stream does
        break;
      }
      const uint8_t* p = bytes(at + in, n);
      if (!p) {
        ok = false;
        break;
      }
      zs.next_in = const_cast<uint8_t*>(p), zs.avail_in = uInt(n);
      in += uint32_t(n);
    }
    zs.next_out = out, zs.avail_out = sizeof(out);
    rc = inflate(&zs, Z_NO_FLUSH);
    if (rc != Z_OK && rc != Z_STREAM_END) {
      ok = false;
      break;
    }
    size_t got = sizeof(out) - zs.avail_out;
    produced += got;
    if (produced > e.usize || (got && !sink(out, got))) ok = false;  // longer than it says: not trusted
  }
  inflateEnd(&zs);
  return ok && produced == e.usize;
}

bool Zip::read(const std::string& name, size_t maxBytes, std::string& out) {
  out.clear();
  bool ok = extract(name, maxBytes, [&](const uint8_t* p, size_t n) {
    out.append(reinterpret_cast<const char*>(p), n);
    return true;
  });
  if (!ok) out.clear();
  return ok;
}

Attributes manifestAttributes(const std::string& text) {
  Attributes out;
  size_t i = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
  std::string line;
  bool last = false;  // the previous line began an attribute: a continuation may follow
  auto end = [&] {
    // a blank line ends the first section; the attributes are in it
    if (line.empty()) return !out.empty();
    if (line[0] == ' ') {
      if (last) out.back().second += line.substr(1);
      return false;
    }
    size_t colon = line.find(':');
    last = colon != std::string::npos && colon > 0;
    if (last) {
      size_t v = colon + 1;
      while (v < line.size() && line[v] == ' ') v++;
      out.push_back({line.substr(0, colon), line.substr(v)});
    }
    return false;
  };
  for (; i < text.size(); i++) {
    char c = text[i];
    if (c == '\r' || c == '\n') {
      if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') i++;  // CR LF is one line end
      if (end()) return out;
      line.clear();
    } else {
      line += c;
    }
  }
  if (!line.empty()) end();
  return out;
}

std::string attribute(const Attributes& a, const std::string& name) {
  for (const auto& kv : a)
    if (kv.first.size() == name.size() && !strcasecmp(kv.first.c_str(), name.c_str())) return kv.second;
  return "";
}

namespace {

std::string trimmed(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) b--;
  return s.substr(a, b - a);
}

// Who made the game: its vendor, but for a publisher's game in the edition a phone came with, which names the
// phone's maker ("MIDlet-Vendor: Nokia"). A Gameloft game says whose it is by the class it starts with all the
// same: Gloft and the game's letters (GloftABCD), in every edition.
std::string makerOf(const std::string& vendor, const std::string& className) {
  size_t dot = className.rfind('.');
  const char* cls = className.c_str() + (dot == std::string::npos ? 0 : dot + 1);
  if (strncmp(cls, "Gloft", 5) != 0 || strcasestr(vendor.c_str(), "gameloft")) return vendor;
  return "Gameloft";
}

}  // namespace

bool readMidlets(Zip& zip, const std::string& jar, std::vector<Midlet>& out) {
  out.clear();
  std::string text;
  if (!zip.read("META-INF/MANIFEST.MF", 64 << 10, text)) return false;
  Attributes a = manifestAttributes(text);
  std::string suite = trimmed(attribute(a, "MIDlet-Name")), vendor = trimmed(attribute(a, "MIDlet-Vendor")),
              version = trimmed(attribute(a, "MIDlet-Version")), suiteIcon = trimmed(attribute(a, "MIDlet-Icon"));
  for (int n = 1; n <= 20; n++) {
    std::string v = attribute(a, "MIDlet-" + std::to_string(n));
    if (v.empty()) {
      if (n == 1) return false;  // MIDlet-1 is how a manifest says it has a game
      break;
    }
    // "name, icon, class": the icon may be left out and the class is the rest
    std::string parts[3];
    size_t from = 0;
    for (int k = 0; k < 3; k++) {
      size_t comma = k < 2 ? v.find(',', from) : std::string::npos;
      parts[k] = trimmed(v.substr(from, comma == std::string::npos ? std::string::npos : comma - from));
      if (comma == std::string::npos) break;
      from = comma + 1;
    }
    Midlet m;
    m.jar = jar, m.number = n, m.suite = suite, m.version = version, m.className = parts[2];
    m.vendor = makerOf(vendor, m.className);
    m.name = parts[0];
    m.icon = !parts[1].empty() ? parts[1] : suiteIcon;
    if (!m.icon.empty() && !zip.has(m.icon)) m.icon.clear();
    out.push_back(std::move(m));
  }
  if (out.size() == 1 && !out[0].suite.empty()) out[0].name = out[0].suite;
  for (Midlet& m : out)
    if (m.name.empty()) m.name = m.suite;
  return !out.empty();
}

}  // namespace rondo
