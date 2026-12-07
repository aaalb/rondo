// midi: a MIDI file made into sound with the Y1's own synthesizer (Sonivox, /system/lib/libsonivox.so), for the
// Games' sound (native/games/runtime/rondo/midp/MidiRender.java runs it once for each sound of a game).
//
//   midi <in.mid> <out.pcm>     out: 16-bit little-endian mono; prints "<rate> <frames> <frames of the notes>"
//
// Android's MediaPlayer plays MIDI with the same library and gives nobody the samples; a game's effects come out
// of it as bass a speaker of the Y1's size can't make, so Rondo takes the samples and mixes them itself
// (docs/dev/games.md). The library is the firmware's and Rondo carries no copy: its few functions are declared
// here as Android 4.2.2 has them (external/sonivox, eas.h and eas_types.h).
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
  const char* path;
  int fd;
  long long offset;
  long long length;
} EasFile;

typedef struct {
  unsigned long libVersion;
  unsigned checkedVersion;
  long maxVoices;
  long numChannels;
  long sampleRate;
  long mixBufferSize;
  unsigned filterEnabled;
  unsigned long buildTimeStamp;
  char* buildGUID;
} EasConfig;

// What EAS_State says, as this library numbers it (seen on the Y1: 1 while the notes go on, 3 while the last of
// them ring out, 5 when all is quiet; a file whose last note is cut dry goes from 1 to 5)
enum { kReady = 0, kPlay = 1, kLastRinging = 3 };

enum { kMaxSeconds = 300 };  // no game's sound is longer; a file that never ends stops here

int main(int argc, char** argv) {
  if (argc != 3) {
    fprintf(stderr, "midi <in.mid> <out.pcm>\n");
    return 2;
  }
  void* lib = dlopen("libsonivox.so", RTLD_NOW);
  if (!lib) {
    fprintf(stderr, "midi: %s\n", dlerror());
    return 1;
  }
  long (*init)(void**) = (long (*)(void**))dlsym(lib, "EAS_Init");
  const EasConfig* (*config)(void) = (const EasConfig* (*)(void))dlsym(lib, "EAS_Config");
  long (*openFile)(void*, EasFile*, void**) = (long (*)(void*, EasFile*, void**))dlsym(lib, "EAS_OpenFile");
  long (*prepare)(void*, void*) = (long (*)(void*, void*))dlsym(lib, "EAS_Prepare");
  long (*render)(void*, short*, long, long*) = (long (*)(void*, short*, long, long*))dlsym(lib, "EAS_Render");
  long (*state)(void*, void*, long*) = (long (*)(void*, void*, long*))dlsym(lib, "EAS_State");
  long (*closeFile)(void*, void*) = (long (*)(void*, void*))dlsym(lib, "EAS_CloseFile");
  long (*shutdown)(void*) = (long (*)(void*))dlsym(lib, "EAS_Shutdown");
  if (!init || !config || !openFile || !prepare || !render || !state || !closeFile || !shutdown) {
    fprintf(stderr, "midi: libsonivox.so is not the one this was written for\n");
    return 1;
  }
  void* eas = NULL;
  long r = init(&eas);
  if (r) {
    fprintf(stderr, "midi: EAS_Init %ld\n", r);
    return 1;
  }
  const EasConfig* c = config();
  if (!c || c->numChannels < 1 || c->numChannels > 2 || c->mixBufferSize < 1 || c->mixBufferSize > 4096 || c->sampleRate < 8000) {
    fprintf(stderr, "midi: a synthesizer set up as none was seen\n");
    return 1;
  }
  EasFile f;
  memset(&f, 0, sizeof f);
  f.fd = open(argv[1], O_RDONLY);
  if (f.fd < 0) {
    perror(argv[1]);
    return 1;
  }
  f.length = lseek(f.fd, 0, SEEK_END);
  lseek(f.fd, 0, SEEK_SET);
  void* stream = NULL;
  if ((r = openFile(eas, &f, &stream)) != 0) {
    fprintf(stderr, "midi: EAS_OpenFile %ld\n", r);
    return 1;
  }
  if ((r = prepare(eas, stream)) != 0) {
    fprintf(stderr, "midi: EAS_Prepare %ld\n", r);
    return 1;
  }
  FILE* out = fopen(argv[2], "wb");
  if (!out) {
    perror(argv[2]);
    return 1;
  }
  int channels = (int)c->numChannels;
  short* buf = (short*)malloc(sizeof(short) * c->mixBufferSize * channels);
  long frames = 0, notes = -1, quiet = 0;
  for (;;) {
    long n = 0;
    if ((r = render(eas, buf, c->mixBufferSize, &n)) != 0) {
      fprintf(stderr, "midi: EAS_Render %ld\n", r);
      return 1;
    }
    int loud = 0;
    for (long i = 0; i < n; i++) {
      int v = channels == 2 ? (buf[2 * i] + buf[2 * i + 1]) / 2 : buf[i];
      buf[i] = (short)v;
      loud |= v > 2 || v < -2;
    }
    if (fwrite(buf, sizeof(short), n, out) != (size_t)n) {
      perror(argv[2]);
      return 1;
    }
    frames += n;
    quiet = loud ? 0 : quiet + n;
    long st = kReady;
    if (state(eas, stream, &st)) break;
    if (st != kReady && st != kPlay && notes < 0) notes = frames;  // the last note is over: what follows rings out
    if (st != kReady && st != kPlay && st != kLastRinging) break;
    // a state numbered as this was not written for, or a note that never dies: a second of silence ends it too
    if (notes >= 0 && quiet > c->sampleRate) break;
    if (frames > c->sampleRate * kMaxSeconds) break;
  }
  if (fclose(out)) {
    perror(argv[2]);
    return 1;
  }
  closeFile(eas, stream);
  shutdown(eas);
  printf("%ld %ld %ld\n", c->sampleRate, frames, notes < 0 ? frames : notes);
  return 0;
}
