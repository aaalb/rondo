// The Games' sound levels and mixing on the Mac (rondo.midp.Voicing, Voice, Clip: no Android in them):
// a bass thump gets all the gain there is and a sound that is loud enough where the Y1's speaker plays gets
// none, the limiter never passes full scale, and a voice ends, loops and dies away to the sample.
//   javac --release 8 -d /tmp/v native/games/runtime/rondo/midp/{Voicing,Voice,Clip}.java &&
//   javac --release 8 -cp /tmp/v -d /tmp/v native/tests/host/VoicingTest.java && java -cp /tmp/v rondo.midp.VoicingTest
package rondo.midp;

import java.util.ArrayList;

public class VoicingTest {
  static int failures = 0;

  static void check(boolean ok, String what) {
    if (!ok) {
      System.err.println("FAILED: " + what);
      failures++;
    }
  }

  static short[] sine(double hz, double amplitude, int n) {
    short[] s = new short[n];
    for (int i = 0; i < n; i++) s[i] = (short) Math.round(amplitude * Math.sin(2 * Math.PI * hz * i / Voicing.RATE));
    return s;
  }

  static double rms(float[] s, int from, int to) {
    double sum = 0;
    for (int i = from; i < to; i++) sum += s[i] * s[i];
    return Math.sqrt(sum / (to - from));
  }

  /** a voice played to its end in chunks of 256, as Mixer does; what it added */
  static float[] play(Voice v, boolean speaker, int room) {
    float[] all = new float[room];
    ArrayList<Voice> born = new ArrayList<Voice>(), tails = new ArrayList<Voice>();
    float[] sum = new float[256];
    int at = 0;
    boolean more = true;
    while ((more || !tails.isEmpty()) && at + 256 <= room) {
      java.util.Arrays.fill(sum, 0);
      if (more) more = v.mix(sum, 256, speaker, born);
      for (int i = tails.size() - 1; i >= 0; i--) {
        if (!tails.get(i).mix(sum, 256, speaker, null)) tails.remove(i);
      }
      for (Voice t : born) {
        float[] rest = new float[256 - t.skip];
        boolean on = t.mix(rest, rest.length, speaker, null);
        for (int i = 0; i < rest.length; i++) sum[t.skip + i] += rest[i];
        t.skip = 0;
        if (on) tails.add(t);
      }
      born.clear();
      System.arraycopy(sum, 0, all, at, 256);
      at += 256;
    }
    return all;
  }

  public static void main(String[] args) {
    int second = Voicing.RATE;

    // the gain: a bass thump has nothing where the speaker plays and gets the most; a tone there at the level
    // aimed for gets none; one 20 dB under it gets 20 dB; nothing is made quieter; silence stays
    check(Voicing.gain(sine(100, 30000, second), second) == Voicing.MOST, "a 100 Hz thump gets the most gain");
    double aimed = Voicing.TARGET * Math.sqrt(2);
    float g = Voicing.gain(sine(2000, aimed, second), second);
    check(Math.abs(g - 1) < 0.03, "a 2 kHz tone at the level aimed for is left as it is: " + g);
    g = Voicing.gain(sine(2000, aimed / 10, second), second);
    check(Math.abs(g - 10) < 0.3, "a 2 kHz tone 20 dB under it gets 20 dB: " + g);
    check(Voicing.gain(sine(2000, 30000, second), second) == 1, "a loud sound is not made quieter");
    check(Voicing.gain(new short[second], second) == 1, "silence gets no gain");
    // the loudest tenth of a second counts, not the whole: a short burst in a second of silence
    short[] burst = new short[second];
    System.arraycopy(sine(2000, aimed / 4, second / 10), 0, burst, second / 2, second / 10);
    g = Voicing.gain(burst, second);
    check(Math.abs(g - 4) < 0.25, "a burst of a tenth of a second is measured alone: " + g);
    // a sound shorter than a tenth of a second is measured over its own length
    g = Voicing.gain(sine(2000, aimed / 4, second / 40), second / 40);
    check(g > 3 && g < 6, "a sound of 25 ms is measured over its length: " + g);

    // the limiter: as it is under the knee, never over the top, rising all the way, the same for both signs
    check(Voicing.limit(1000) == 1000 && Voicing.limit(-Voicing.KNEE) == -Voicing.KNEE, "under the knee a sample is left as it is");
    float last = 0;
    boolean rising = true, under = true;
    for (float v = 0; v < 2000000; v += 137) {
      float l = Voicing.limit(v);
      rising &= l >= last;
      under &= l <= Voicing.TOP && Voicing.limit(-v) == -l;
      last = l;
    }
    check(rising, "the limiter rises with its input");
    check(under, "the limiter never passes full scale, for either sign");

    // a voice: 0.5 s of notes (a 2 kHz tone), then 0.25 s that ring out
    int notes = second / 2, length = notes + second / 4;
    short[] s = sine(2000, 4000, length);
    Clip clip = new Clip(s, length, notes, 3f);
    final int[] told = {0};
    final int[] toldAt = {-1};
    Voice.Listener count = new Voice.Listener() {
      public void notesOver(Voice v) {
        told[0]++;
        toldAt[0] = v.pos;
      }
    };
    Voice v = new Voice(clip, count, 0);
    float[] out = play(v, true, 2 * second);
    check(told[0] == 1, "the owner is told once that the notes are over: " + told[0]);
    double want = 4000 / Math.sqrt(2) * 3;
    check(Math.abs(rms(out, second / 10, notes) - want) / want < 0.03, "through the speaker a tone above the high-pass comes out at the gain: " + rms(out, second / 10, notes));
    check(rms(out, notes, length) > want * 0.9, "what rings out is played");
    check(rms(out, length + 256, length + 2000) == 0, "and then nothing");
    // through headphones the whole sound and the same part raised: nearly the same level for a tone above the
    // high-pass (the two are a little out of step there, which is the filter's nature)
    out = play(new Voice(clip, null, 0), false, 2 * second);
    check(Math.abs(rms(out, second / 10, notes) - want) / want < 0.07, "through headphones the tone is at the gain too: " + rms(out, second / 10, notes));
    // bass: nothing of it through the speaker, all of it through headphones
    Clip thump = new Clip(sine(80, 20000, second), second, second, Voicing.MOST);
    out = play(new Voice(thump, null, 0), true, 2 * second);
    check(rms(out, second / 4, second) < 20000 / Math.sqrt(2) * Voicing.MOST * 0.002, "80 Hz is not sent to the speaker: " + rms(out, second / 4, second));
    out = play(new Voice(thump, null, 0), false, 2 * second);
    check(rms(out, second / 4, second) > 20000 / Math.sqrt(2) * 0.9, "80 Hz is sent to headphones: " + rms(out, second / 4, second));
    // the player's volume
    v = new Voice(clip, null, 0);
    v.level = 0.5f;
    out = play(v, true, 2 * second);
    check(Math.abs(rms(out, second / 10, notes) - want / 2) / want < 0.03, "half the volume is half the level");

    // twice: the notes come twice, to the sample, the first time's ringing goes on under the second, told once
    told[0] = 0;
    v = new Voice(clip, count, 0);
    v.again = 1;
    out = play(v, true, 3 * second);
    check(told[0] == 1, "a sound played twice is over once: " + told[0]);
    check(rms(out, notes + second / 10, notes + second / 5) > want * 1.2, "the first time rings on under the second");
    check(rms(out, 2 * notes + second / 20, 2 * notes + second / 5) > want * 0.9 && rms(out, 2 * notes + length - notes + 512, 3 * second - 512) == 0, "the second time ends as one play does");
    // without end: still going after five seconds
    v = new Voice(clip, null, 0);
    v.again = -1;
    out = play(v, true, 5 * second);
    check(rms(out, 4 * second, 5 * second - 256) > want * 0.9, "a sound without end goes on");

    // dying away: gone after the fade's length, whatever was left, and its owner is told (once)
    told[0] = 0;
    v = new Voice(clip, count, 0);
    float[] sum = new float[256];
    for (int i = 0; i < 10; i++) v.mix(sum, 256, true, null);
    v.fade = 1000;
    int chunks = 0;
    java.util.Arrays.fill(sum, 0);
    boolean more = true;
    float[] faded = new float[256 * 8];
    while (more && chunks < 8) {
      java.util.Arrays.fill(sum, 0);
      more = v.mix(sum, 256, true, null);
      System.arraycopy(sum, 0, faded, chunks * 256, 256);
      chunks++;
    }
    check(!more && chunks == 4, "a voice that dies away over 1000 samples is gone in four chunks: " + chunks);
    check(rms(faded, 0, 250) > rms(faded, 700, 950) && rms(faded, 1001, 256 * 8) == 0, "it gets quieter, and then nothing");
    check(told[0] == 1, "its owner is told: " + told[0]);
    // one that goes round and is let go does not come back
    v = new Voice(clip, null, 0);
    v.again = -1;
    for (int i = 0; i < 10; i++) v.mix(sum, 256, true, null);
    v.fade = 500;
    more = true;
    for (int i = 0; i < 10 && more; i++) more = v.mix(sum, 256, true, null);
    check(!more, "a looping voice that is let go ends");

    // a clip with no notes at all (an empty MIDI) asked to loop: over, not round and round in one call
    v = new Voice(new Clip(new short[0], 0, 0, 1), null, 0);
    v.again = -1;
    check(!v.mix(sum, 256, true, new ArrayList<Voice>()), "an empty sound is over at once");

    if (failures > 0) {
      System.err.println(failures + " failed");
      System.exit(1);
    }
    System.out.println("voicing_test: all passed");
  }
}
