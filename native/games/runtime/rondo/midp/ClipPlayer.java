package rondo.midp;

import java.io.File;
import java.util.ArrayList;
import javax.microedition.media.Control;
import javax.microedition.media.MediaException;
import javax.microedition.media.Player;
import javax.microedition.media.PlayerListener;
import javax.microedition.media.control.VolumeControl;

/**
 * MMAPI's Player for a MIDI sound that Rondo plays itself: the samples MidiRender made, a voice in Mixer for
 * each play. A phone had one synthesizer and a game lets a sound go (deallocate) to play the next: here the
 * one that is let go in the middle dies away in a moment, and one whose notes are over rings out under the
 * next, as its last note does on a phone.
 */
final class ClipPlayer implements Player, VolumeControl, Voice.Listener {
  private static final int AGAIN_FADE = Mixer.RATE / 25;      // started again while it is on: the old one goes in 40 ms
  private static final int STOP_FADE = Mixer.RATE / 33;       // stop(): 30 ms, no click
  private static final int CUT_FADE = Mixer.RATE * 8 / 100;   // let go in the middle: 80 ms

  private final File file;
  private final String type;
  private final MidiRender.Job job;
  private final ArrayList<PlayerListener> listeners = new ArrayList<PlayerListener>();
  private Clip clip;
  private int state = UNREALIZED;
  private int loops = 1, level = 100;
  private boolean muted;
  private Voice voice;  // the play that is on and whose notes are not over
  private int resumeAt;       // where stop() left it: start() goes on from there (MMAPI)

  ClipPlayer(File file, String type, MidiRender.Job job) {
    this.file = file;
    this.type = type;
    this.job = job;
  }

  public synchronized void realize() throws MediaException {
    if (state == CLOSED) throw new IllegalStateException();
    if (state == UNREALIZED) state = REALIZED;
  }

  public synchronized void prefetch() throws MediaException {
    if (Host.stats) Host.note("prefetch " + file.getName() + " in state " + state);
    realize();
    if (state >= PREFETCHED) return;
    if (clip == null) clip = MidiRender.need(job);
    state = PREFETCHED;
  }

  public void start() throws MediaException {
    synchronized (this) {
      prefetch();
      if (state == STARTED) {
        // MMAPI: nothing. A game that asks for a sound again while it is on (a step every 200 milliseconds, a
        // sound of 230) means a new one, and its own rule has let it through; music that loops just goes on
        if (loops < 0) return;
        voice.fade = AGAIN_FADE;
        resumeAt = 0;
      }
      Voice v = new Voice(clip, this, resumeAt);
      v.level = muted ? 0 : level / 100f;
      v.again = loops < 0 ? -1 : loops - 1;
      resumeAt = 0;
      voice = v;
      state = STARTED;
      Mixer.add(v);
      if (Host.stats)
        Host.note("start " + file.getName() + " loops " + loops + " level " + level + ", gain " + Math.round(200 * Math.log10(clip.gain)) / 10.0 + " dB, to " + (Mixer.speaker() ? "the speaker" : "headphones"));
    }
    fire(PlayerListener.STARTED, Long.valueOf(0));
  }

  public void stop() throws MediaException {
    long at;
    synchronized (this) {
      if (state != STARTED) return;
      if (Host.stats) Host.note("stop " + file.getName());
      resumeAt = voice.pos < clip.notes ? voice.pos : 0;
      voice.fade = STOP_FADE;
      voice = null;
      state = PREFETCHED;
      at = resumeAt * 1000000L / Mixer.RATE;
    }
    fire(PlayerListener.STOPPED, Long.valueOf(at));
  }

  public synchronized void deallocate() {
    if (Host.stats) Host.note("deallocate " + file.getName() + " in state " + state);
    if (state == CLOSED) return;
    cut();
    if (state >= PREFETCHED) state = REALIZED;
  }

  public synchronized void close() {
    if (state == CLOSED) return;
    if (Host.stats) Host.note("close " + file.getName());
    cut();
    state = CLOSED;
    clip = null;
    file.delete();
    Sound.closed(this);
  }

  /** a play that is in the middle of its notes dies away; one that only rings out is left to */
  private void cut() {
    if (voice != null) voice.fade = CUT_FADE;
    voice = null;
    resumeAt = 0;
  }

  /** Mixer, on its own thread: the notes of a play are over. The game is told on the thread that may wait for it */
  public void notesOver(final Voice v) {
    Sound.later(new Runnable() {
      public void run() {
        ended(v);
      }
    });
  }

  private void ended(Voice v) {
    long length;
    synchronized (this) {
      if (v != voice || state != STARTED) return;  // a play that was stopped or let go meanwhile
      if (Host.stats) Host.note("ended " + file.getName());
      voice = null;  // what is left of it rings out
      state = PREFETCHED;
      length = clip.notes * 1000000L / Mixer.RATE;
    }
    fire(PlayerListener.END_OF_MEDIA, Long.valueOf(length));
  }

  private void fire(String event, Object data) {
    ArrayList<PlayerListener> copy;
    synchronized (listeners) {
      copy = new ArrayList<PlayerListener>(listeners);
    }
    if (Host.stats) Host.note("event " + event + " of " + file.getName() + " to " + copy.size() + " listeners");
    for (PlayerListener l : copy) {
      try {
        l.playerUpdate(this, event, data);
      } catch (Throwable t) {
        Host.log("player listener: " + t);
      }
    }
  }

  public synchronized long setMediaTime(long now) throws MediaException {
    if (clip == null) return 0;
    int at = (int) Math.max(0, Math.min(clip.notes, now * Mixer.RATE / 1000000L));
    if (state == STARTED) {
      voice.fade = STOP_FADE;
      Voice v = new Voice(clip, this, at);
      v.level = voice.level;
      v.again = voice.again;
      voice = v;
      Mixer.add(v);
    } else {
      resumeAt = at;
    }
    return at * 1000000L / Mixer.RATE;
  }

  public synchronized long getMediaTime() {
    if (clip == null) return TIME_UNKNOWN;
    return (voice != null ? Math.min(voice.pos, clip.notes) : resumeAt) * 1000000L / Mixer.RATE;
  }

  public synchronized int getState() {
    return state;
  }

  public synchronized long getDuration() {
    return clip == null ? TIME_UNKNOWN : clip.notes * 1000000L / Mixer.RATE;
  }

  public String getContentType() {
    return type;
  }

  public synchronized void setLoopCount(int count) {
    if (count == 0) throw new IllegalArgumentException();
    loops = count;
    if (voice != null) voice.again = count < 0 ? -1 : count - 1;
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
    if (voice != null) voice.level = muted ? 0 : level / 100f;
  }

  public synchronized boolean isMuted() {
    return muted;
  }

  public synchronized int setLevel(int l) {
    level = Math.max(0, Math.min(100, l));
    if (voice != null) voice.level = muted ? 0 : level / 100f;
    return level;
  }

  public synchronized int getLevel() {
    return level;
  }
}
