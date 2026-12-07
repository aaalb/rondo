// Java ME games on the card. A .jar is a zip, and a game's name and icon are in its manifest, where a
// phone's menu read them from. This only reads: nothing here runs a game.
#pragma once
#include <stdint.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace rondo {

// A zip read where it lies: the central directory is walked a window at a time, never held, and an
// entry's data is inflated in pieces. The buffers stay small on purpose. The screens call this on a
// thread of the process that draws, and a large allocation there can hold up a frame
// (docs/device/native.md, "Keeping frames on time").
class Zip {
 public:
  Zip() = default;
  ~Zip();
  Zip(const Zip&) = delete;
  Zip& operator=(const Zip&) = delete;

  // False for a file that isn't a zip, a zip64 one (a game is far from 4 GB) or one over 512 MB.
  bool open(const std::string& path);
  bool has(const std::string& name);
  // The entry's bytes, in order, to sink (false from it stops). False when the entry is missing, damaged,
  // encrypted or longer than maxBytes. The name is matched exactly, then without regard to case; a
  // leading "/" (a manifest writes "/icon.png") doesn't count.
  bool extract(const std::string& name, size_t maxBytes, const std::function<bool(const uint8_t*, size_t)>& sink);
  bool read(const std::string& name, size_t maxBytes, std::string& out);

 private:
  struct Entry {
    uint32_t flags = 0, method = 0, csize = 0, usize = 0, offset = 0;
  };
  // len bytes at off, from the window (loaded as needed); valid until the next call. tail: a backward
  // scan, so the window ends at the request instead of starting there.
  const uint8_t* bytes(uint64_t off, size_t len, bool tail = false);
  bool find(const std::string& name, Entry& out);
  int fd_ = -1;
  uint64_t size_ = 0, base_ = 0, dirOffset_ = 0, dirSize_ = 0;
  size_t have_ = 0;
  uint32_t count_ = 0;
  uint8_t window_[16384];
};

// The attributes of a manifest's first section (the one before the first blank line), in order:
// continuation lines joined, every kind of line end, a leading byte order mark dropped.
using Attributes = std::vector<std::pair<std::string, std::string>>;
Attributes manifestAttributes(const std::string& text);
// An attribute's value by name, without regard to case ("" none)
std::string attribute(const Attributes& a, const std::string& name);

// What a game's menu shows for one MIDlet of a suite
struct Midlet {
  std::string jar;        // the file
  int number = 1;         // MIDlet-<number>
  std::string name;       // its own name, else the suite's (MIDlet-Name)
  std::string suite;      // MIDlet-Name
  std::string vendor;     // who made it: MIDlet-Vendor, or the publisher its class names (jar.cpp's makerOf)
  std::string version;    // MIDlet-Version
  std::string icon;       // the PNG's name inside the jar ("" none)
  std::string className;  // the class to start
};
// The MIDlets of the jar's manifest, in order (none: not a game, or no readable manifest). A suite with
// one MIDlet is shown under its suite's name (MIDlet-Name), as a phone lists it; with several, each one
// under its own. The icon is the MIDlet's, else the suite's (MIDlet-Icon), as long as the jar has it.
bool readMidlets(Zip& zip, const std::string& jar, std::vector<Midlet>& out);

}  // namespace rondo
