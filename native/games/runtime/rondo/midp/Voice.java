package rondo.midp;

import java.util.ArrayList;

/**
 * One play of a clip in Mixer: where it is, how loud, whether it goes round again or dies away. No Android in
 * here: the Mac's tests run it (native/tests/host/VoicingTest.java).
 */
final class Voice {
  /** who is told that a voice's notes are over (on the mixer's thread: it must not wait for anything) */
  interface Listener {
    void notesOver(Voice v);
  }

  final Clip clip;
  final Listener owner;
  volatile int pos;          // the next sample
  volatile float level = 1;  // the player's volume, 0 to 1
  volatile int again;        // plays after this one: -1 without end
  volatile int fade;         // above 0: it dies away over this many samples and is gone
  // the mixer thread's own
  boolean ringing;  // its notes are over: what is left rings out and nobody is told again
  int skip;         // born in the middle of a chunk (a loop's tail): that far into it
  private int fadeLeft = -1, fadeLength;
  private float x1, x2, y1, y2, u1, u2, v1, v2;  // the high-pass's memory

  Voice(Clip clip, Listener owner, int from) {
    this.clip = clip;
    this.owner = owner;
    pos = from;
  }

  /** adds the next n samples of this voice to sum; false when it is over. born: a voice this one starts */
  boolean mix(float[] sum, int n, boolean speaker, ArrayList<Voice> born) {
    final short[] s = clip.samples;
    final int end = clip.length, notes = clip.notes;
    final float[] a = Voicing.HIGH_1, b = Voicing.HIGH_2;
    final float lv = level;
    final float high = (speaker ? clip.gain : clip.gain - 1) * lv, whole = speaker ? 0 : lv;
    int p = pos;
    if (fade > 0 && fadeLeft < 0) fadeLeft = fadeLength = fade;
    for (int i = 0; i < n; i++) {
      if (!ringing && p >= notes) {
        if (again != 0 && fadeLeft < 0 && notes > 0) {
          // once more from the start, to the sample; what rings of this time goes on under it as a voice of its own
          if (p < end && born != null) {
            Voice tail = new Voice(clip, null, p);
            tail.ringing = true;
            tail.level = lv;
            tail.x1 = x1;
            tail.x2 = x2;
            tail.y1 = y1;
            tail.y2 = y2;
            tail.u1 = u1;
            tail.u2 = u2;
            tail.v1 = v1;
            tail.v2 = v2;
            tail.skip = i;
            born.add(tail);
          }
          if (again > 0) again--;
          p = 0;
          x1 = x2 = y1 = y2 = u1 = u2 = v1 = v2 = 0;
        } else {
          ringing = true;
          if (owner != null) owner.notesOver(this);
        }
      }
      if (p >= end) break;
      float x = s[p++];
      float h = a[0] * x + a[1] * x1 + a[2] * x2 - a[3] * y1 - a[4] * y2;
      x2 = x1;
      x1 = x;
      y2 = y1;
      y1 = h;
      float o = b[0] * h + b[1] * u1 + b[2] * u2 - b[3] * v1 - b[4] * v2;
      u2 = u1;
      u1 = h;
      v2 = v1;
      v1 = o;
      float out = high * o + whole * x;
      if (fadeLeft >= 0) {
        sum[i] += out * fadeLeft / fadeLength;
        if (--fadeLeft < 0) {
          // died away: over, whatever was left of it (its owner let it go, or is told now, as at the end of its notes)
          p = end;
          if (!ringing) {
            ringing = true;
            if (owner != null) owner.notesOver(this);
          }
          break;
        }
      } else {
        sum[i] += out;
      }
    }
    pos = p;
    return p < end;
  }
}
