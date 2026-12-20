// Tags and durations read straight from the files (FLAC, MP4/M4A, MP3 with ID3v2, Ogg Vorbis/Opus,
// WAV), the fields today's Rondo takes from MediaMetadataRetriever. The other formats' (WMA, APE,
// WavPack, AIFF, DSD...) come from a fallback reader (FFmpeg's, player/probe.h).
#pragma once
#include <string>
#include <vector>

namespace rondo {

struct Tags {
  std::string title, artist, albumArtist, album, genre;
  // the artists, one each, when the tags name several separately (several ARTIST fields, an ID3v2.4
  // TPE1 with several values); artist then shows them all, ", " between. Empty when there's one.
  std::vector<std::string> artists;
  // the album's artists, the same way (several ALBUMARTIST fields, an ID3v2.4 TPE2 with several values):
  // Watch The Throne under JAY-Z and under Kanye West; albumArtist then shows them all
  std::vector<std::string> albumArtists;
  int track = 0;
  int disc = 0;  // 0: not set
  int year = 0;  // 0: not set
  int durationSec = -1;  // -1: unknown
  bool read = false;     // the file was understood
};

Tags readTags(const char* path);

// what reads the rest: called when the file wasn't understood here, or left a title or the length out
using TagsReader = bool (*)(const char* path, Tags& t);
void setFallbackTagsReader(TagsReader reader);  // at startup, before any scan

}  // namespace rondo
