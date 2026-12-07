# Games: how Java ME games run on the Y1

For working on Games (the main menu's entry). What an owner sees is in [Using Rondo](../using.md#games).

Rondo comes with no game and no picture of one. A game is a MIDlet `.jar` the owner copies to a `Games`
folder; its name and icon are read from its manifest, and everything else of it stays in its own file.

## The pieces

```
native/core/jar.{h,cpp}       a zip and a manifest read in small windows (the list, its icons); host-tested
native/shell/games_screens.cpp  the list: scans Games/ on both cards after the screen has slid in, at SCHED_IDLE
native/shell/game_player.cpp    a game running: converts it once, starts it, shows its frames, sends the buttons
native/games/runtime/         Rondo's MIDP runtime in Java (javax.microedition.*) and its host (rondo.midp)
native/games/runtime/rondo/midp/tool/   Patcher (class files made ready) and Convert (patch, then dx)
native/games/midi/            the MIDI helper: a game's MIDI made into samples by the firmware's Sonivox
native/games/testgame/        "Rondo Test Game", a MIDlet written for the tests
native/games/jvm-harness/     stub MIDP for a desktop JVM: where a game stops, with the JVM's own NPE messages
tools/native/games-java.sh    builds all of it (javac of Android Studio's JDK and the SDK's d8); no installs
tools/native/y1-dev.sh games  puts the runtime, dx, the MIDI helper and some jars on a Y1 for a development run
```

## The process model

The game runs in a process of its own: Android's Dalvik is still in the firmware, and `app_process` runs a
dex jar without any framework service ([notes](../device/native.md#java-on-the-y1-dalvik)).

- `rondo` starts it with `vfork` and `execve` (0.7 ms for the UI thread), at nice 5, with the environment
  init gave Rondo and none of its descriptors but the property workspace's.
- The game's own jar is on its class path too: games ask `String.class` for their files, which only the
  class path can answer (and the runtime's loader answers for the game's own classes).
- It draws with Skia (`android.graphics`) into a bitmap and copies each finished frame into
  `/dev/rondo-game.fb` (tmpfs, 614 KB): a 64-byte header (magic `RGFB`, width, height, the ready slot, a frame
  count), then two frames of R G B A bytes, so Rondo never reads one half written. Rondo uploads the ready
  frame with `glTexSubImage2D` when the count has changed and draws it at 1.5x (320 × 240 to 480 × 360).
- Keys and control travel on an abstract local socket `rondo-game`, one line each: `D <code>` and `U <code>` (a
  MIDP key code down and up), `P` and `R` (pause, resume), `Q` (leave); from the game `X` (it ended itself).
- A held game (the pause card, another screen over it, the screen off) has its sound paused and its painting
  stopped, and is stopped with `SIGSTOP`: Diamond Rush's own thread kept a whole core after `pauseApp`.
  `SIGCONT` before `R` or `Q`. The game is not told (`pauseApp`, `hideNotify`): a game given back that way shows
  its own pause menu, a second one behind Rondo's card, and a key sent on resuming (the card's Press *) would
  land in it. A game is told only when it is left (`Q`: `destroyApp`, where games save).
- The music volume goes to `Prefs::gameVolume` (3) while the game is on screen and comes back after; the
  music that was playing waits.

## Making a game's jar ready (once per game)

A jar holds class files; Dalvik wants dex. The first start runs `rondo.midp.tool.Convert` in a process of
its own (`app_process -Xmx128m`, runtime.jar and dx.jar on the class path):

1. `Patcher` rewrites every call of `Class.getResourceAsStream` into `rondo.midp.Res.open(Class, String)`: the
   same operands and result, so the class's constant pool gets one entry pointing at a static method and each
   `invokevirtual` of it becomes `invokestatic` (the bytecode is walked instruction by instruction). On a phone
   every class shares one loader, so a game may ask any class, even `String.class`; on Dalvik a boot class has
   no jar to look in. Class files only go on, the other files stay in the game's jar.
2. `dx` (the Android SDK's dexer 1.7, Apache 2.0, from Maven Central by `tools/native/deps.sh dx`, turned into dex
   by d8 at build time and carried as `games/dx.jar`) makes `classes.dex`. `--no-optimize`: 27 s for
   Diamond Rush's 300 KB on the Y1, 98 s with the optimizer, and Dalvik optimizes what it runs.

The result is `game-dex/<name>-<size>-<time>.dex.jar` in the data folder (written whole to a `.part.jar` and
renamed); a changed or put-back jar is made again, and the older conversions are deleted.

## What the runtime has

`midlet` (MIDlet, with the host's start, pause and destroy), `lcdui` (Canvas, GameCanvas without Sprite and
its layers, Graphics, Image, Font, Display, Command, Alert), `media` (Manager, Player and VolumeControl: MIDI
over Rondo's own mixer, see Sound below, and `Manager.playTone` over `AudioTrack`), `rms` (RecordStore: one file a
store, written whole and renamed, in `/data/rondo/games/<name>/rms`). Resources come whole from memory, as a
phone gives them: a game reads "all of it" with one `read` call and marks and skips.

### Sound

A phone game's sounds are small MIDI files, and a game plays them through one `Player` each, one at a time.
Android's own way to play MIDI (`MediaPlayer`, Sonivox inside mediaserver) fails a game on the Y1 three ways,
all measured (the capture below):

- **It is bass the speaker can't play.** Sonivox voices a phone's effects low: of Diamond Rush's landing rock
  96 % of the energy is under 300 Hz, of its hits 97 %, and in what the Y1's speaker gives (600 Hz and up)
  the effects are 10 to 19 dB under the game's music. At a game's volume (3 to 5 of 13) they were not heard.
- **It can't be used twice.** After a stop or an end `prepare()` fails (`EAS_Prepare failed [-31]`), so every
  play needs a new `MediaPlayer`.
- **It doesn't say when a sound is over**: not at all for a short MIDI, or a second late. A game counts a sound
  as playing until it is told (END_OF_MEDIA) and leaves out the sounds of lower rank meanwhile.

So Rondo plays a game's MIDI itself:

1. **`games/midi`** (`native/games/midi/midi.c`, 5 KB) turns a MIDI file into samples with the firmware's own
   `libsonivox.so` (`dlopen`; the EAS calls of Android 4.2.2), 22050 Hz mono, far faster than it plays. It
   prints the rate, the length and where the notes end (EAS's state leaves "play": what follows is the last
   notes dying away). A process of its own, so a file Sonivox chokes on costs one sound and not the game.
2. **`MidiRender`** has every sound made in the background as the game loads it (Diamond Rush's 21 in 3.8 s,
   while its logos show) and keeps them in `games/<name>/sound-cache/` (`<crc32>-<length>.clip`, 4 MB for
   Diamond Rush, read back in 4 ms each; a clip unread for 90 days is deleted). A sound asked for before it is
   made goes to the front of the line.
3. **`Voicing`** gives each sound a gain, once: the loudest tenth of a second of what it has above 500 Hz is
   brought up to -12 dBFS, by 24 dB at most and never down. Music that is already there keeps its level; a
   thump that was all bass comes up to it.
4. **`Mixer`** plays them: one `AudioTrack` that never stops while the game runs (the Y1's output takes 160 ms
   to wake, most of a 230 ms effect), 93 ms of buffer, up to 12 voices, a soft limiter. On the speaker a voice
   is its high part alone times its gain (the bass would only eat the little room there is); on headphones
   and Bluetooth it is the whole sound plus the lift. The route is asked every 0.7 s (`AudioSystem.
   getDevicesForStream`, which asks no permission: anything that does hangs here, with no system server).
5. **`ClipPlayer`** is the MMAPI `Player` over it, and tells the game a sound is over at the sample its notes
   end. `start()` on a sound that is on starts it again (a rock that tumbles lands every 200 ms); a sound cut
   short fades in 30 to 80 ms and one that only rings out is left to.

`Voicing` and `Voice` are plain Java and host-tested (`voicing_test`). What isn't MIDI (and MIDI, if the helper
or the track is missing) goes the old way: a fresh `MediaPlayer` for each play and a watchdog for its end
(`Sound.Pl`).

**What a game doesn't ask for can't be heard.** Diamond Rush in the 320 × 240 edition tested (Nokia, 1.1.6)
asks for a sound when a rock lands, a chest opens, the hero is hurt and for its jingles, and for none when he
walks through leaves or takes a diamond: with every sound call logged (below), two leaves and three diamonds
gave no call, and the rocks that then fell gave one each.

**Hearing what the Y1 plays, without ears.** MediaTek's audio HAL writes what it sends to the codec, after the
stream volume, when `streamout.pcm.dump` is 1: `/sdcard/mtklog/audio_dump/streamout.pcm`, 44.1 kHz stereo s16.
mediaserver can't write to the card here, so point `/sdcard` somewhere it can for the test (`mount -o
remount,rw /`, then the link to a `chmod 777` folder in `/data/local/tmp`, and both put back after). The file
is opened when the output next wakes (hold the game a few seconds first) and is written until it sleeps again,
whatever the property says by then: 176 KB a second, so hold or leave the game to end it, and delete it.

Not there yet: `Sprite`, `TiledLayer`, `LayerManager`, `Form` and the other high-level screens, Nokia UI,
WAV, AMR and MP3 players, vibration, `platformRequest`, screens other than 320 × 240.

## Working on it

```bash
tools/native/deps.sh dx                      # once: dx
tools/native/build.sh rondo && tools/native/y1-dev.sh push
tools/native/y1-dev.sh games path/to/game.jar   # the runtime, dx and the jar to a Y1
RONDO_GAME_STATS=1 RONDO_SLOW=1 tools/native/y1-dev.sh start
adb logcat -s System.out System.err rondo-game  # the game's output and the runtime's own lines
tools/native/games-java.sh run game.jar MIDletClass   # on the Mac's JVM, with no graphics
```

`RONDO_GAME_STATS=1` makes the game process log its paint rate and cost every 5 s and every sound call (each
sound's length and gain as it is made or read, each start with its route, each end). An installed Rondo does
the same when `/data/rondo/game-stats` exists as a game starts. `game.log` in the data folder
(`/data/local/tmp/rondo/` for a development run) has what the game process wrote to stderr, and `game.log.1`
the run before.
