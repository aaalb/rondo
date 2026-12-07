#!/usr/bin/env bash
# A development run on a Y1 over adb: the build in native/build/y1 goes to /data/local/tmp/rondo, with
# the folders it runs from, and runs there in place of the firmware's Rondo. Nothing is installed: the
# firmware's Rondo (/system/rondo, or an update in /data/rondo/<version>) and everything in /data/rondo
# stay as they are, and `stop` starts it again. A development run keeps its own settings, prefs and
# library in /data/local/tmp/rondo (copied from /data/rondo by the first push), so what you try there
# doesn't touch the Y1's own. The development switches work in it (RONDO_*, Menu held 2 s quits).
#
#   tools/native/y1-dev.sh push [name...]    strip and push: rondo, and the tools you name (inject); the
#                                            libraries and fonts go the first time only
#   tools/native/y1-dev.sh games [game.jar...]  build the Java ME runtime (tools/native/games-java.sh), push it, dx and midi
#                                            with the test game and the jars named (the Y1 converts them)
#   tools/native/y1-dev.sh start             stop the firmware's Rondo and run this one; RONDO_SLOW=1,
#                                            RONDO_PLAYER_LOG=1 and the other RONDO_* variables of the
#                                            shell it is run from (plain values) go along
#   tools/native/y1-dev.sh stop              end it and start the firmware's Rondo again
#   tools/native/y1-dev.sh shot <file.png>   a screenshot of the screen now
#   tools/native/y1-dev.sh log [lines]       the end of its log
#   tools/native/y1-dev.sh key <name> [ms]   a button, or:  wheel <count> [gap ms] [cw|ccw]  (inject's)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SDK=${ANDROID_SDK:-$HOME/Library/Android/sdk}
ADB=${ADB:-$SDK/platform-tools/adb}
STRIP=${STRIP:-$SDK/ndk/23.2.8568313/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-strip}
D=/data/local/tmp/rondo
B=$ROOT/native/build/y1
y1() { "$ADB" shell "$@"; }

push_file() {  # <local file> <name in D>
  "$ADB" push "$1" "$D/$2" > /dev/null
}
# what a build doesn't change (the libraries, the fonts) goes once
push_once() {
  [[ $(y1 "[ -f $D/$2 ] && echo yes" | tr -d '\r') == yes ]] || push_file "$1" "$2"
}

cmd=${1:-}
shift || true
case $cmd in
  push)
    [[ -x $B/rondo ]] || { echo "y1-dev: build first: tools/native/build.sh rondo" >&2; exit 1; }
    y1 "mkdir -p $D/lib $D/fonts $D/lang $D/dashboard"
    for n in rondo "$@"; do
      "$STRIP" -o "$B/$n.stripped" "$B/$n"
      push_file "$B/$n.stripped" "$n"
      y1 "chmod 755 $D/$n"
      rm -f "$B/$n.stripped"
    done
    for f in libavcodec.so libavformat.so libavutil.so libswresample.so; do push_once "$ROOT/native/third_party/y1/lib/$f" "lib/$f"; done
    push_once "$ROOT/native/assets/fonts/Roboto-Regular.ttf" fonts/Roboto-Regular.ttf
    push_once "$ROOT/native/third_party/y1/fonts/NotoColorEmoji.ttf" fonts/NotoColorEmoji.ttf
    push_once "$ROOT/native/assets/advances.bin" advances.bin
    push_once "$ROOT/native/assets/kerning.bin" kerning.bin
    for f in "$ROOT"/lang/*.json; do push_file "$f" "lang/$(basename "$f")"; done
    # the dashboard's page: the one built here, else the Y1's own (a copy on the Y1)
    if [[ -f $ROOT/native/dashboard/dist/index.html ]]; then
      for f in index.html app.js app.css app.js.gz app.css.gz; do push_file "$ROOT/native/dashboard/dist/$f" "dashboard/$f"; done
    else
      y1 "own=/system/rondo; [ -f /data/rondo/current ] && [ -d /data/rondo/\$(cat /data/rondo/current) ] && own=/data/rondo/\$(cat /data/rondo/current); cp -r \$own/dashboard/. $D/dashboard/"
    fi
    # its own settings, once: a copy of the Y1's
    y1 "for f in config.json prefs.json library.db; do [ -f $D/\$f ] || [ ! -f /data/rondo/\$f ] || cp /data/rondo/\$f $D/\$f; done"
    {
      echo '#!/system/bin/sh'
      echo "cd $D"
      echo "LD_LIBRARY_PATH=$D/lib:/vendor/lib:/system/lib exec ./rondo --config $D/config.json"
    } > "$B/run.sh"
    push_file "$B/run.sh" run.sh
    y1 "chmod 755 $D/run.sh"
    echo "y1-dev: pushed to $D"
    ;;
  games)
    # the Java ME runtime and dx built (tools/native/games-java.sh) and pushed with the test game and the jars
    # named, which go to the Y1's internal storage (Games/); the Y1 converts each one when it is first started
    "$ROOT/tools/native/games-java.sh" > /dev/null
    "$ROOT/tools/native/build.sh" midi > /dev/null
    y1 "mkdir -p $D/games /storage/sdcard1/Games"
    push_file "$ROOT/native/build/games/runtime.jar" games/runtime.jar
    [[ -f $ROOT/native/build/games/dx.jar ]] && push_file "$ROOT/native/build/games/dx.jar" games/dx.jar
    # the MIDI helper beside the runtime, where the runtime looks for it
    "$STRIP" -o "$B/midi.stripped" "$B/midi"
    push_file "$B/midi.stripped" games/midi
    rm -f "$B/midi.stripped"
    y1 "chmod 755 $D/games/midi"
    for jar in "$ROOT/native/build/games/Rondo Test Game.jar" "$@"; do
      "$ADB" push "$jar" "/storage/sdcard1/Games/$(basename "$jar")" > /dev/null 2>&1
      echo "y1-dev: $(basename "$jar" .jar)"
    done
    ;;
  start)
    y1 "[ -f $D/rondo.pid ] && kill \$(cat $D/rondo.pid) 2>/dev/null; stop rondo; sleep 1"
    vars=""
    while IFS='=' read -r k v; do
      [[ $k == RONDO_* && $v =~ ^[A-Za-z0-9._:/-]*$ ]] && vars+="$k=$v "
    done < <(env)
    y1 "cd $D; (${vars}RONDO_USB_PROMPT=0 RONDO_SCREEN_ON=1 ./run.sh > rondo.log 2>&1 </dev/null &); sleep 2"
    echo "y1-dev: running ($(y1 "cat $D/rondo.pid" | tr -d '\r'))"
    ;;
  stop)
    y1 "[ -f $D/rondo.pid ] && kill -INT \$(cat $D/rondo.pid) 2>/dev/null; sleep 1; start rondo"
    echo "y1-dev: the firmware's Rondo is starting again"
    ;;
  shot)
    out=${1:?y1-dev: shot <file.png>}
    # done once rondo logs "screenshot saved" again
    y1 "rm -f $D/shot.png; n=\$(grep -c 'screenshot saved' $D/rondo.log); kill -USR1 \$(cat $D/rondo.pid); i=0; while [ \$(grep -c 'screenshot saved' $D/rondo.log) -le \$n ] && [ \$i -lt 80 ]; do sleep 0.1; i=\$((i+1)); done"
    "$ADB" pull "$D/shot.png" "$out" > /dev/null
    echo "$out"
    ;;
  log) y1 "tail -n ${1:-40} $D/rondo.log" ;;
  key | wheel) y1 "$D/inject $cmd $*" ;;
  *) sed -n 2,17p "$0"; exit 2 ;;
esac
