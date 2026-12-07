package rondo.midp;

import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.media.MediaPlayer;
import android.os.Handler;
import android.os.HandlerThread;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import javax.microedition.media.Control;
import javax.microedition.media.MediaException;
import javax.microedition.media.Player;
import javax.microedition.media.PlayerListener;
import javax.microedition.media.control.VolumeControl;

/**
 * A game's sound (MMAPI's Manager and Player). A MIDI sound, which is what a phone game has, is made into
 * samples once (MidiRender) and played by Rondo's own mixer (Mixer, ClipPlayer), at a level that is heard on
 * the Y1 (Voicing). Anything else (a WAV, an AMR), and MIDI too where the mixer or its helper is missing, is
 * written to a file and played by Android's MediaPlayer (Pl, below): Android calls a MediaPlayer's listeners
 * on the thread that made it, so they are made on a thread with a looper.
 */
public final class Sound {
  private static HandlerThread thread, eventThread;
  private static Handler handler, events;
  private static File dir;
  private static int serial = 0;
  private static final ArrayList<Pl> players = new ArrayList<Pl>();
  private static final ArrayList<ClipPlayer> clips = new ArrayList<ClipPlayer>();
  private static boolean mixing;  // Rondo's mixer is up and the MIDI helper is there

  private Sound() {}

  static void init(String data) {
    dir = new File(data, "sound");
    dir.mkdirs();
    File[] old = dir.listFiles();
    if (old != null) for (File f : old) f.delete();  // the last run's
    // The first thread makes MediaPlayers and watches them, and waits for no lock of a Player: the game's thread
    // waits for it with its Player locked. What a Player has to do on hearing that it is over, taking its lock
    // and calling the game, is done on the second.
    thread = new HandlerThread("rondo-media");
    thread.start();
    handler = new Handler(thread.getLooper());
    eventThread = new HandlerThread("rondo-media-events");
    eventThread.start();
    events = new Handler(eventThread.getLooper());
    // A game plays one sound at a time and asks every player to say when it ends (MMAPI's end of media): until
    // it hears so, it counts the sound as playing and leaves out every sound of lower rank. A completion that
    // MediaPlayer never reports (a very short MIDI) would silence them for good, so players are looked at too.
    handler.postDelayed(new Runnable() {
      public void run() {
        ArrayList<Pl> copy;
        synchronized (players) {
          copy = new ArrayList<Pl>(players);
        }
        for (Pl p : copy) p.check();
        handler.postDelayed(this, 100);
      }
    }, 100);
    // The audio output goes to sleep a few seconds after the last sound, and wakes with its first write taking
    // 160 milliseconds or more, the Y1's amplifier not up for the first of it: the mixer's track is always
    // playing while the game is on (silence between the sounds), whoever plays the sounds
    mixing = Mixer.start() && MidiRender.init(data);
  }

  /** on the thread that may wait for the game (a listener of the game's takes the game's locks) */
  static void later(Runnable r) {
    events.post(r);
  }

  private static MediaPlayer newPlayer() {
    final MediaPlayer[] made = new MediaPlayer[1];
    synchronized (made) {
      handler.post(new Runnable() {
        public void run() {
          synchronized (made) {
            made[0] = new MediaPlayer();
            made.notifyAll();
          }
        }
      });
      try {
        while (made[0] == null) made.wait();
      } catch (InterruptedException e) {
        return null;
      }
    }
    return made[0];
  }

  public static Player create(InputStream in, String type) throws IOException, MediaException {
    ByteArrayOutputStream bytes = new ByteArrayOutputStream();
    byte[] buf = new byte[4096];
    int n;
    while ((n = in.read(buf)) > 0) {
      bytes.write(buf, 0, n);
      if (bytes.size() > (4 << 20)) throw new MediaException("too big");
    }
    byte[] all = bytes.toByteArray();
    // by what it is, whatever the game calls it ("audio/midi", "audio/x-mid", nothing)
    boolean midi = all.length > 4 && all[0] == 'M' && all[1] == 'T' && all[2] == 'h' && all[3] == 'd';
    String ext = midi ? ".mid" : type == null ? ".bin" : type.contains("mid") ? ".mid" : type.contains("wav") ? ".wav" : type.contains("amr") ? ".amr" : type.contains("mpeg") ? ".mp3" : ".bin";
    File f = new File(dir, "s" + (serial++) + ext);
    FileOutputStream out = new FileOutputStream(f);
    out.write(all);
    out.close();
    if (Host.stats) Host.note("sound " + f.getName() + " " + f.length() + " bytes, " + type);
    if (mixing && midi) {
      ClipPlayer c = new ClipPlayer(f, type, MidiRender.add(f));
      synchronized (clips) {
        clips.add(c);
      }
      return c;
    }
    Pl p = new Pl(f, type);
    synchronized (players) {
      players.add(p);
    }
    return p;
  }

  static void pauseAll() {
    Mixer.hold(true);
    synchronized (players) {
      for (Pl p : players) p.hold();
    }
  }

  static void resumeAll() {
    Mixer.hold(false);
    synchronized (players) {
      for (Pl p : players) p.unhold();
    }
  }

  static void closeAll() {
    ArrayList<ClipPlayer> all;
    synchronized (clips) {
      all = new ArrayList<ClipPlayer>(clips);
    }
    for (ClipPlayer c : all) c.close();
    synchronized (players) {
      for (Pl p : new ArrayList<Pl>(players)) p.close();
    }
  }

  static void closed(ClipPlayer c) {
    synchronized (clips) {
      clips.remove(c);
    }
  }

  /** Manager.playTone: a note (MIDI numbers, 69 is 440 Hz), in milliseconds, volume 0-100 */
  public static void tone(int note, final int ms, final int volume) throws MediaException {
    if (note < 0 || note > 127 || volume < 0 || volume > 100) throw new IllegalArgumentException();
    final double hz = 440.0 * Math.pow(2, (note - 69) / 12.0);
    new Thread(new Runnable() {
      public void run() {
        int rate = 22050;
        short[] s = new short[rate * ms / 1000];
        for (int i = 0; i < s.length; i++) s[i] = (short) (Math.sin(i * 2 * Math.PI * hz / rate) * 3200 * volume / 100);
        AudioTrack t = new AudioTrack(AudioManager.STREAM_MUSIC, rate, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT,
            Math.max(4096, s.length * 2), AudioTrack.MODE_STATIC);
        t.write(s, 0, s.length);
        t.play();
        try {
          Thread.sleep(ms + 50);
        } catch (InterruptedException e) {
          // done
        }
        t.release();
      }
    }, "rondo-tone").start();
  }

  /**
   * A sound MediaPlayer plays (not a MIDI of Rondo's own mixer).
   * One MediaPlayer plays one go and is let go. Sonivox (MIDI in mediaserver) can't be used again: after a stop
   * (or an end) prepare() fails with EAS_Prepare -31, and a start() after the end plays a short piece of the
   * sound or nothing. A game that stops a sound and plays it again, or plays one sound over and over, would
   * hear the first play only; so every play is on a fresh player (a few milliseconds to make), and MMAPI's
   * states are kept here, not taken from the player's.
   */
  private static final class Pl implements Player, VolumeControl {
    private final File file;
    private final String type;
    // what the watchdog reads without the lock: volatile
    private volatile MediaPlayer mp;  // the player of the play that is ready or going on, if any
    private volatile int state = UNREALIZED;
    private volatile long startedAt;
    private volatile boolean held;
    private volatile int loops = 1;
    private int level = 100;
    private long duration = TIME_UNKNOWN;
    private boolean muted;
    private final ArrayList<PlayerListener> listeners = new ArrayList<PlayerListener>();

    Pl(File f, String type) {
      file = f;
      this.type = type;
    }

    public synchronized void realize() throws MediaException {
      if (state == CLOSED) throw new IllegalStateException();
      if (state == UNREALIZED) state = REALIZED;
    }

    /** a player of its own for the next play, ready to start */
    private void make() throws MediaException {
      if (mp != null) return;
      MediaPlayer m = null;
      try {
        m = newPlayer();
        final MediaPlayer mine = m;
        m.setDataSource(file.getPath());
        m.setOnCompletionListener(new MediaPlayer.OnCompletionListener() {
          public void onCompletion(MediaPlayer x) {
            over(mine);
          }
        });
        float v = muted ? 0 : level / 100f;
        m.setVolume(v, v);
        m.setLooping(loops < 0);
        m.prepare();
        duration = m.getDuration() * 1000L;
        mp = m;
      } catch (Exception e) {
        if (m != null) m.release();
        Host.note("sound " + file.getName() + " can't be prepared: " + e);
        throw new MediaException(e.toString());
      }
    }

    /** the player is let go at once: what it has not played is not heard */
    private void drop() {
      if (mp != null) {
        mp.release();
        mp = null;
      }
    }

    /**
     * the play is over: Sonivox says so when it has made the last of the sound, a hundred milliseconds or more before
     * it is heard (what is in the buffers), and letting the player go cuts that off, so it goes a little later
     */
    private void retire() {
      final MediaPlayer m = mp;
      mp = null;
      if (m == null) return;
      events.postDelayed(new Runnable() {
        public void run() {
          m.release();
        }
      }, 1000);
    }

    public synchronized void prefetch() throws MediaException {
      if (Host.stats) Host.note("prefetch " + file.getName() + " in state " + state);
      realize();
      if (state >= PREFETCHED) return;
      make();
      state = PREFETCHED;
    }

    public synchronized void start() throws MediaException {
      long began = Host.stats ? System.nanoTime() : 0;
      prefetch();
      if (state == STARTED) {
        // MMAPI: nothing. A game that asks for a sound again while it is still on (a step every 200 milliseconds,
        // a sound of 230) means a new one, and its own rule has let it through; the old one dies away on its own
        if (loops < 0 || held) return;
        retire();
        state = PREFETCHED;
      }
      make();  // the sound has been played, or stopped for good: a player is made again
      if (!held) mp.start();
      startedAt = System.currentTimeMillis();
      state = STARTED;
      if (Host.stats) Host.note("start " + file.getName() + " loops " + loops + " level " + level + (held ? " (held)" : "") + " took " + (System.nanoTime() - began) / 1000000 + " ms");
      fire(PlayerListener.STARTED, Long.valueOf(0));
    }

    public synchronized void stop() throws MediaException {
      if (state != STARTED) return;
      if (Host.stats) Host.note("stop " + file.getName());
      mp.pause();  // start() goes on from here (MMAPI)
      state = PREFETCHED;
      fire(PlayerListener.STOPPED, Long.valueOf(getMediaTime()));
    }

    public synchronized void deallocate() {
      if (Host.stats) Host.note("deallocate " + file.getName() + " in state " + state);
      if (state == CLOSED) return;
      drop();
      if (state >= PREFETCHED) state = REALIZED;
    }

    public synchronized void close() {
      if (state == CLOSED) return;
      if (Host.stats) Host.note("close " + file.getName());
      state = CLOSED;
      drop();
      file.delete();
      synchronized (players) {
        players.remove(this);
      }
    }

    /** a sound that is over without MediaPlayer having said so (see Sound.init); on the media thread, no lock */
    void check() {
      MediaPlayer m = mp;
      if (state != STARTED || held || m == null || loops < 0 || System.currentTimeMillis() - startedAt < 150) return;
      try {
        if (m.isPlaying()) return;
      } catch (IllegalStateException e) {
        return;  // let go meanwhile
      }
      if (Host.stats) Host.note("watchdog: " + file.getName() + " is over and MediaPlayer didn't say");
      over(m);
    }

    private void over(final MediaPlayer m) {
      events.post(new Runnable() {
        public void run() {
          ended(m);
        }
      });
    }

    /** the play on this player is over (a player of an earlier play that says so late is not heard) */
    private void ended(MediaPlayer from) {
      long length;
      synchronized (this) {
        if (state != STARTED || from != mp) return;
        if (Host.stats) Host.note("ended " + file.getName());
        if (loops > 1) {
          loops--;
          retire();
          try {
            make();
            mp.start();
            startedAt = System.currentTimeMillis();
          } catch (MediaException e) {
            state = PREFETCHED;
          }
          if (state == STARTED) return;
        }
        state = PREFETCHED;
        retire();
        length = duration;
      }
      fire(PlayerListener.END_OF_MEDIA, Long.valueOf(length));
    }

    private void fire(String event, Object data) {
      if (Host.stats) Host.note("event " + event + " of " + file.getName() + " to " + listeners.size() + " listeners");
      ArrayList<PlayerListener> copy;
      synchronized (listeners) {
        copy = new ArrayList<PlayerListener>(listeners);
      }
      for (PlayerListener l : copy) {
        try {
          l.playerUpdate(this, event, data);
        } catch (Throwable t) {
          Host.log("player listener: " + t);
        }
      }
    }

    synchronized void hold() {
      held = true;
      if (state == STARTED && mp != null) mp.pause();
    }

    synchronized void unhold() {
      held = false;
      if (state == STARTED && mp != null) mp.start();
    }

    public synchronized long setMediaTime(long now) throws MediaException {
      if (mp != null && state >= PREFETCHED) mp.seekTo((int) (now / 1000));
      return now;
    }

    public synchronized long getMediaTime() {
      return mp != null && state >= PREFETCHED ? mp.getCurrentPosition() * 1000L : TIME_UNKNOWN;
    }

    public synchronized int getState() {
      return state;
    }

    public synchronized long getDuration() {
      return duration;
    }

    public String getContentType() {
      return type;
    }

    public synchronized void setLoopCount(int count) {
      if (count == 0) throw new IllegalArgumentException();
      loops = count;
      if (mp != null) mp.setLooping(count < 0);
    }

    public void addPlayerListener(PlayerListener l) {
      if (l == null) return;
      synchronized (listeners) {
        listeners.add(l);
      }
    }

    public void removePlayerListener(PlayerListener l) {
      synchronized (listeners) {
        listeners.remove(l);
      }
    }

    public Control[] getControls() {
      return new Control[] {this};
    }

    public Control getControl(String type) {
      return type.equals("VolumeControl") || type.equals("javax.microedition.media.control.VolumeControl") ? this : null;
    }

    // VolumeControl
    public synchronized void setMute(boolean mute) {
      muted = mute;
      apply();
    }

    public boolean isMuted() {
      return muted;
    }

    public synchronized int setLevel(int l) {
      level = Math.max(0, Math.min(100, l));
      apply();
      return level;
    }

    public int getLevel() {
      return level;
    }

    private void apply() {
      if (mp != null) {
        float v = muted ? 0 : level / 100f;
        mp.setVolume(v, v);
      }
    }
  }
}
