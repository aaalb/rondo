package rondo.midp;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.LinkedList;
import java.util.zip.CRC32;
import javax.microedition.media.MediaException;

/**
 * A game's MIDI sounds made into samples, each once: the helper beside the runtime (native/games/midi, the
 * Y1's own Sonivox) writes them, and they are kept in the game's folder (sound-cache/, named after the MIDI's
 * checksum) with the gain Voicing gave them, so a game's second start reads files and makes nothing.
 *
 * The making is on a thread of its own, in the order the game made its players, so a game's loading doesn't
 * wait for it (Diamond Rush's 21 sounds take three seconds the first time); a sound that is asked for before
 * its turn goes to the front, and who asked waits for it.
 */
final class MidiRender {
  private static final int MAGIC = 0x52434c31;  // "RCL1": another number when a clip file, or how one is made, changes
  private static final int HEADER = 20;         // magic, rate, samples, samples of the notes, gain
  private static final long KEPT_FOR = 90L * 24 * 3600 * 1000;  // a clip no game has read for that long goes

  private static File helper, cache;
  private static final LinkedList<Job> queue = new LinkedList<Job>();

  private MidiRender() {}

  /** one sound to make: its clip, or that it can't be made */
  static final class Job {
    final File midi;
    private Clip clip;
    private boolean failed;

    Job(File midi) {
      this.midi = midi;
    }
  }

  /** false: no helper (a runtime pushed without it), and the sounds go to MediaPlayer */
  static boolean init(String data) {
    String path = System.getProperty("java.class.path", "");
    int colon = path.indexOf(':');
    File runtime = new File(colon < 0 ? path : path.substring(0, colon));
    helper = new File(runtime.getParentFile(), "midi");
    if (!helper.isFile()) {
      Host.note("sound: no " + helper + ": the sounds go to MediaPlayer");
      return false;
    }
    if (!helper.canExecute()) helper.setExecutable(true);
    cache = new File(data, "sound-cache");
    cache.mkdirs();
    File[] old = cache.listFiles();
    long now = System.currentTimeMillis();
    if (old != null) {
      for (File f : old) {
        // what a run that was cut off left half made, and what no game reads any more
        if (!f.getName().endsWith(".clip") || now - f.lastModified() > KEPT_FOR) f.delete();
      }
    }
    Thread t = new Thread(new Runnable() {
      public void run() {
        work();
      }
    }, "rondo-midi");
    t.setDaemon(true);
    t.setPriority(Thread.MIN_PRIORITY);
    t.start();
    return true;
  }

  static Job add(File midi) {
    Job j = new Job(midi);
    synchronized (queue) {
      queue.addLast(j);
      queue.notifyAll();
    }
    return j;
  }

  /** the job's clip, waited for if it is not made yet (it goes to the front) */
  static Clip need(Job j) throws MediaException {
    synchronized (queue) {
      if (j.clip == null && !j.failed && queue.remove(j)) queue.addFirst(j);
      long until = System.currentTimeMillis() + 30000;
      while (j.clip == null && !j.failed) {
        long left = until - System.currentTimeMillis();
        if (left <= 0) throw new MediaException("the sound is not made yet");
        try {
          queue.wait(left);
        } catch (InterruptedException e) {
          throw new MediaException("interrupted");
        }
      }
      if (j.failed) throw new MediaException("the sound can't be made");
      return j.clip;
    }
  }

  private static void work() {
    for (;;) {
      Job j;
      synchronized (queue) {
        while (queue.isEmpty()) {
          try {
            queue.wait();
          } catch (InterruptedException e) {
            return;
          }
        }
        j = queue.removeFirst();
      }
      Clip c = null;
      try {
        c = make(j.midi);
      } catch (Throwable e) {
        Host.note("sound " + j.midi.getName() + " can't be made: " + e);
      }
      synchronized (queue) {
        j.clip = c;
        j.failed = c == null;
        queue.notifyAll();
      }
    }
  }

  private static Clip make(File midi) throws Exception {
    byte[] bytes = new byte[(int) midi.length()];
    RandomAccessFile in = new RandomAccessFile(midi, "r");
    try {
      in.readFully(bytes);
    } finally {
      in.close();
    }
    CRC32 crc = new CRC32();
    crc.update(bytes);
    String key = String.format("%08x-%d", Long.valueOf(crc.getValue()), Integer.valueOf(bytes.length));
    File kept = new File(cache, key + ".clip");
    Clip c = load(kept);
    if (c != null) {
      kept.setLastModified(System.currentTimeMillis());
      if (Host.stats) Host.note("sound " + midi.getName() + " read: " + describe(c));
      return c;
    }
    long began = System.nanoTime();
    File pcm = new File(cache, key + ".pcm");
    String said = run(midi, pcm);
    try {
      String[] n = said.trim().split(" ");
      int rate = Integer.parseInt(n[0]), frames = Integer.parseInt(n[1]), notes = Integer.parseInt(n[2]);
      if (rate != Mixer.RATE) throw new IOException("a synthesizer at " + rate + " Hz");
      if (frames <= 0 || pcm.length() < 2L * frames) throw new IOException("no samples");
      short[] s = new short[frames];
      byte[] raw = new byte[2 * frames];
      RandomAccessFile p = new RandomAccessFile(pcm, "r");
      try {
        p.readFully(raw);
      } finally {
        p.close();
      }
      ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(s);
      // the end of what rings out is silence for a second or more: not kept
      int length = frames;
      while (length > notes && s[length - 1] >= -2 && s[length - 1] <= 2) length--;
      c = new Clip(s, length, notes, Voicing.gain(s, length));
    } finally {
      pcm.delete();
    }
    save(kept, c);
    if (Host.stats) Host.note("sound " + midi.getName() + " made in " + (System.nanoTime() - began) / 1000000 + " ms: " + describe(c));
    return c;
  }

  private static String describe(Clip c) {
    return c.notes * 1000L / Mixer.RATE + " ms of notes, " + c.length * 1000L / Mixer.RATE + " ms in all, gain " + Math.round(200 * Math.log10(c.gain)) / 10.0 + " dB";
  }

  /** the helper's line: "<rate> <samples> <samples of the notes>" */
  private static String run(File midi, File pcm) throws Exception {
    final Process p = Runtime.getRuntime().exec(new String[] {helper.getPath(), midi.getPath(), pcm.getPath()});
    Thread guard = new Thread(new Runnable() {
      public void run() {
        try {
          Thread.sleep(20000);
          p.destroy();  // a file Sonivox never comes back from
        } catch (InterruptedException e) {
          // done in time
        }
      }
    }, "rondo-midi-guard");
    guard.setDaemon(true);
    guard.start();
    try {
      String line = new BufferedReader(new InputStreamReader(p.getInputStream())).readLine();
      int code = p.waitFor();
      if (code != 0 || line == null) {
        String why = new BufferedReader(new InputStreamReader(p.getErrorStream())).readLine();
        throw new IOException("the helper ended with " + code + (why == null ? "" : ": " + why));
      }
      return line;
    } finally {
      guard.interrupt();
      p.destroy();
    }
  }

  private static Clip load(File f) {
    if (!f.isFile()) return null;
    try {
      byte[] raw = new byte[(int) f.length()];
      RandomAccessFile in = new RandomAccessFile(f, "r");
      try {
        in.readFully(raw);
      } finally {
        in.close();
      }
      ByteBuffer b = ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
      if (raw.length < HEADER || b.getInt(0) != MAGIC || b.getInt(4) != Mixer.RATE) throw new IOException("not a clip");
      int length = b.getInt(8), notes = b.getInt(12);
      float gain = b.getFloat(16);
      if (length <= 0 || raw.length != HEADER + 2L * length || notes < 0 || notes > length || !(gain >= 1 && gain <= Voicing.MOST)) throw new IOException("a broken clip");
      short[] s = new short[length];
      b.position(HEADER);
      b.asShortBuffer().get(s);
      return new Clip(s, length, notes, gain);
    } catch (Throwable e) {
      f.delete();  // made again
      return null;
    }
  }

  private static void save(File f, Clip c) {
    File part = new File(f.getPath() + ".part");
    try {
      ByteBuffer b = ByteBuffer.allocate(HEADER + 2 * c.length).order(ByteOrder.LITTLE_ENDIAN);
      b.putInt(MAGIC).putInt(Mixer.RATE).putInt(c.length).putInt(c.notes).putFloat(c.gain);
      b.asShortBuffer().put(c.samples, 0, c.length);
      FileOutputStream out = new FileOutputStream(part);
      try {
        out.write(b.array());
      } finally {
        out.close();
      }
      if (!part.renameTo(f)) part.delete();
    } catch (Throwable e) {
      part.delete();  // not kept: made again next time
    }
  }
}
