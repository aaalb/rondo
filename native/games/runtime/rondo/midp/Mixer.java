package rondo.midp;

import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import java.lang.reflect.Method;
import java.util.ArrayList;

/**
 * The game's sounds as Rondo has them in samples (MidiRender), mixed here into one track that is always
 * playing: a sound starts with the next write (no player to make), a second one sounds over the first, and
 * the output never goes to sleep between two sounds (it wakes late, and the Y1's amplifier with it).
 *
 * Through the Y1's speaker a sound is played as what is above 500 Hz of it, at its gain (Voicing): the speaker
 * makes nothing of the rest. Through headphones or a Bluetooth speaker the whole sound is played and the same
 * part is raised by the same gain, so the bass that is there is heard too.
 */
final class Mixer {
  static final int RATE = Voicing.RATE;
  private static final int CHUNK = 256;         // samples a write: 12 ms
  private static final int ROUTE_EVERY = 64;    // chunks between two looks at where the sound goes: 0.7 s
  private static final int MOST_VOICES = 12;    // more at once is a game gone wrong: the oldest dies away
  private static final int SPEAKER = 2;         // AudioSystem.DEVICE_OUT_SPEAKER

  private static final ArrayList<Voice> voices = new ArrayList<Voice>();
  private static final Object holdLock = new Object();
  private static volatile boolean held;
  private static volatile boolean speaker = true;
  private static AudioTrack track;

  private Mixer() {}

  /** the track and its thread; false when the Y1 gives no track (the sounds then go to MediaPlayer) */
  static boolean start() {
    try {
      int size = AudioTrack.getMinBufferSize(RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
      if (size <= 0) size = 4096;
      // the smallest the Y1 allows (93 ms): what is in it is how late a sound is
      track = new AudioTrack(AudioManager.STREAM_MUSIC, RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT, size, AudioTrack.MODE_STREAM);
      if (track.getState() != AudioTrack.STATE_INITIALIZED) throw new IllegalStateException("no track");
    } catch (Throwable e) {
      Host.note("sound: no track of Rondo's own (" + e + "): the sounds go to MediaPlayer");
      track = null;
      return false;
    }
    Thread t = new Thread(new Runnable() {
      public void run() {
        try {
          loop();
        } catch (Throwable e) {
          Host.note("sound: the mixer stopped: " + e);
        }
      }
    }, "rondo-mixer");
    t.setDaemon(true);
    t.start();
    return true;
  }

  static void add(Voice v) {
    synchronized (voices) {
      if (voices.size() >= MOST_VOICES) voices.get(0).fade = RATE / 50;
      voices.add(v);
    }
  }

  /** the game is held: nothing sounds and the output may sleep; and given back */
  static void hold(boolean on) {
    synchronized (holdLock) {
      held = on;
      holdLock.notifyAll();
    }
  }

  static boolean speaker() {
    return speaker;
  }

  private static void loop() throws InterruptedException {
    try {
      android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_AUDIO);
    } catch (Throwable e) {
      // as it is, then
    }
    Method devices = null;
    try {
      devices = Class.forName("android.media.AudioSystem").getMethod("getDevicesForStream", int.class);
    } catch (Throwable e) {
      Host.note("sound: can't ask where the sound goes (" + e + "): taken for the speaker");
    }
    final float[] sum = new float[CHUNK];
    final short[] out = new short[CHUNK];
    final ArrayList<Voice> now = new ArrayList<Voice>(), born = new ArrayList<Voice>();
    int chunks = 0;
    boolean silent = true;
    track.play();
    for (;;) {
      if (held) {
        try {
          track.pause();
        } catch (IllegalStateException e) {
          // let go
        }
        synchronized (holdLock) {
          while (held) holdLock.wait();
        }
        track.play();
        chunks = 0;
      }
      if (devices != null && chunks++ % ROUTE_EVERY == 0) {
        try {
          boolean is = ((Integer) devices.invoke(null, AudioManager.STREAM_MUSIC)).intValue() == SPEAKER;
          if (is != speaker && Host.stats) Host.note("sound goes to " + (is ? "the speaker" : "headphones"));
          speaker = is;
        } catch (Throwable e) {
          devices = null;
        }
      }
      now.clear();
      synchronized (voices) {
        now.addAll(voices);
      }
      if (now.isEmpty()) {
        if (!silent) java.util.Arrays.fill(out, (short) 0);
        silent = true;
      } else {
        java.util.Arrays.fill(sum, 0);
        final boolean sp = speaker;
        for (int i = 0; i < now.size(); i++) {
          Voice v = now.get(i);
          if (!v.mix(sum, CHUNK, sp, born)) {
            synchronized (voices) {
              voices.remove(v);
            }
          }
        }
        // what a looping voice left ringing: from where in this chunk it was born
        for (int i = 0; i < born.size(); i++) {
          Voice v = born.get(i);
          int skip = v.skip;
          v.skip = 0;
          if (mixFrom(v, sum, skip, sp)) {
            synchronized (voices) {
              voices.add(v);
            }
          }
        }
        born.clear();
        for (int i = 0; i < CHUNK; i++) out[i] = (short) Voicing.limit(sum[i]);
        silent = false;
      }
      // waits for room: the output paces this thread
      if (track.write(out, 0, CHUNK) < 0) Thread.sleep(20);
    }
  }

  /** a voice born at sample `from` of the chunk adds the rest of the chunk */
  private static boolean mixFrom(Voice v, float[] sum, int from, boolean speaker) {
    if (from <= 0) return v.mix(sum, CHUNK, speaker, null);
    float[] rest = new float[CHUNK - from];
    boolean more = v.mix(rest, rest.length, speaker, null);
    for (int i = 0; i < rest.length; i++) sum[from + i] += rest[i];
    return more;
  }
}
