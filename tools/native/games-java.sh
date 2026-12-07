#!/usr/bin/env bash
# Builds Rondo's Java ME runtime and its test game (native/games/), with the JDK of Android Studio and
# d8 from the Android SDK's build-tools: nothing to install. Output in native/build/games/:
#   runtime.jar     the MIDP runtime as dex (classes.dex): what app_process runs
#   dx.jar          dx, the dexer the Y1 turns a game's jar into dex with, itself as dex (tools/native/deps.sh dx
#                   downloads dx-1.7.jar; without it there is no dx.jar and the Y1 can't convert a game)
#   runtime-classes the runtime as class files, for converting a game against on the Mac
#   Rondo Test Game.jar   the test MIDlet as a phone would have it (class files, its icon and tune)
# A game is a jar of class files; the Y1 makes it dex the first time it is started (rondo.midp.tool.Convert).
#
#   tools/native/games-java.sh                    build the runtime, dx and the test game
#   tools/native/games-java.sh convert <in.jar> <out.dex.jar>   convert a game on the Mac, for tests (after the build)
#   tools/native/games-java.sh run <game.jar> <MIDlet class>    run a game on the Mac's JVM with stub graphics
#                                            (native/games/jvm-harness), for where it stops: the JVM's own
#                                            NullPointerException messages name what was null
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SDK=${ANDROID_SDK:-$HOME/Library/Android/sdk}
JBR=${JAVA_HOME:-"/Applications/Android Studio.app/Contents/jbr/Contents/Home"}
D8=${D8:-$(ls -d "$SDK"/build-tools/*/d8 | sort -V | tail -1)}
ANDROID_JAR=${ANDROID_JAR:-$(ls -d "$SDK"/platforms/android-*/android.jar | sort -V | tail -1)}
export JAVA_HOME=$JBR PATH="$JBR/bin:$PATH"
OUT=$ROOT/native/build/games
G=$ROOT/native/games
convert() {  # <in.jar> <out.dex.jar>: on the Mac, for tests: the class files made ready, then dex for API 17, against the runtime
  local patched
  patched=$(mktemp -d)/patched.jar
  java -cp "$OUT/runtime-classes" rondo.midp.tool.Patcher "$1" "$patched"
  "$D8" --min-api 17 --lib "$ANDROID_JAR" --classpath "$OUT/runtime-classes" --output "$2" "$patched"
  rm -rf "$(dirname "$patched")"
}
if [[ ${1:-} == convert ]]; then
  convert "$2" "$3"
  exit
fi
if [[ ${1:-} == run ]]; then
  mkdir -p "$OUT/harness-classes"
  # the runtime's own record stores, so saves behave as on the Y1; Java options go on: JAVA_OPTS="-Dharness.keys=3000:-5 -Dharness.run=20000"
  javac --release 8 -Xlint:-options -d "$OUT/harness-classes" $(find "$G/jvm-harness" -name '*.java') "$G"/runtime/javax/microedition/rms/*.java
  mkdir -p "$OUT/runtime-classes"
  # the class files made ready as the Y1 makes them: the harness's Res stands in for the runtime's
  java -cp "$OUT/runtime-classes" rondo.midp.tool.Patcher "$2" "$OUT/harness-game.jar"
  java ${JAVA_OPTS:-} -cp "$OUT/harness-classes" harness.H "$OUT/harness-game.jar" "$3"
  exit
fi
rm -rf "$OUT" && mkdir -p "$OUT/runtime-classes" "$OUT/test-classes" "$OUT/stage"
# release 8: the oldest javac of this JDK writes; d8 turns any class file into dex for API 17
javac --release 8 -Xlint:-options -cp "$ANDROID_JAR" -d "$OUT/runtime-classes" $(find "$G/runtime" -name '*.java')
(cd "$OUT/runtime-classes" && jar cf ../runtime-classes.jar .)
"$D8" --min-api 17 --lib "$ANDROID_JAR" --output "$OUT/runtime.jar" "$OUT/runtime-classes.jar"
# dx (deps.sh downloads dx-1.7.jar): itself turned into dex, so the Y1's Java can run it. The runtime's Convert calls it.
DX=$ROOT/native/third_party/dx/dx-1.7.jar
if [[ -f $DX ]]; then
  "$D8" --min-api 17 --lib "$ANDROID_JAR" --output "$OUT/dx.jar" "$DX" > /dev/null 2>&1
else
  echo "games: no dx-1.7.jar (tools/native/deps.sh dx): the Y1 can't convert a game's jar without it" >&2
fi
javac --release 8 -Xlint:-options -cp "$OUT/runtime-classes" -d "$OUT/test-classes" "$G/testgame/test/TestMidlet.java"
# A game of the phones' time has class files of version 45 to 49 and dx 1.7 reads up to 51: this JDK writes 52 at
# least, so the test game's version is set to 49 (it uses nothing newer than Java 5 does, and no lambdas)
python3 - "$OUT/test-classes" <<'PY'
import sys, pathlib
for f in pathlib.Path(sys.argv[1]).rglob("*.class"):
    b = bytearray(f.read_bytes())
    b[4:8] = bytes([0, 0, 0, 49])
    f.write_bytes(bytes(b))
PY
cp "$G"/testgame/res/* "$OUT/stage/"
jar cfm "$OUT/Rondo Test Game.jar" "$G/testgame/manifest.mf" -C "$OUT/test-classes" . -C "$OUT/stage" .
echo "games: runtime.jar $(wc -c < "$OUT/runtime.jar") bytes, Rondo Test Game.jar $(wc -c < "$OUT/Rondo Test Game.jar") bytes"
