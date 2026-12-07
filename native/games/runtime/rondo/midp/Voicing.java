package rondo.midp;

/**
 * How loud a game's sound has to be played to be heard on the Y1. No Android in here: the Mac's tests run it
 * (native/tests/host/VoicingTest.java).
 *
 * A phone game's effects are a few drum notes at full force, and Sonivox makes of them almost only bass: of
 * Diamond Rush's landing rock, its hits and its hurt hero, 77 to 97 percent of the energy is below 300 Hz,
 * and what a speaker of the Y1's size can make (from some 500 Hz up) is 10 to 19 dB under the same part of
 * the game's music. The music is heard and the effects are not. So a sound is measured in that
 * part alone (the loudest tenth of a second of it, behind a high-pass), and its gain brings that to one level
 * for every sound: a sound that is already there is left as it is, none is made quieter.
 */
final class Voicing {
  static final int RATE = 22050;  // Sonivox's

  /** the level every sound's loudest tenth of a second is brought to, above 500 Hz: -12 dB of full scale */
  static final float TARGET = 32768f * 0.2512f;

  /** no sound is raised more: 24 dB, where Sonivox's own noise would come up with it */
  static final float MOST = 15.85f;

  /** Butterworth's fourth-order high-pass at 500 Hz as two sections, each {b0, b1, b2, a1, a2} */
  static final float[] HIGH_1 = section(500, 0.5412), HIGH_2 = section(500, 1.3066);

  /** where the limiter starts to bend, and the top it never passes */
  static final float KNEE = 32768f * 0.6f, TOP = 32767f;

  private Voicing() {}

  static float[] section(double hz, double q) {
    double w = 2 * Math.PI * hz / RATE, alpha = Math.sin(w) / (2 * q), cos = Math.cos(w), a0 = 1 + alpha;
    return new float[] {(float) ((1 + cos) / 2 / a0), (float) (-(1 + cos) / a0), (float) ((1 + cos) / 2 / a0), (float) (-2 * cos / a0), (float) ((1 - alpha) / a0)};
  }

  /** the loudest tenth of a second of what is above 500 Hz in the first n samples: its RMS, in sample units */
  static float loudest(short[] s, int n) {
    final float[] a = HIGH_1, b = HIGH_2;
    final int window = RATE / 10;
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, v1 = 0, v2 = 0;
    float[] squares = new float[Math.min(window, Math.max(n, 1))];  // the last tenth of a second, as a ring
    double sum = 0, best = 0;
    for (int i = 0; i < n; i++) {
      float x = s[i];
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
      int at = i % squares.length;
      sum += o * o - squares[at];
      squares[at] = o * o;
      if (sum > best) best = sum;
    }
    // a sound shorter than the window is measured over its own length
    return (float) Math.sqrt(best / Math.min(squares.length, Math.max(n, 1)));
  }

  /** the gain a sound is played with: what brings its loudest part above 500 Hz to TARGET, from 1 to MOST */
  static float gain(short[] s, int n) {
    float loud = loudest(s, n);
    if (loud < 1) return 1;  // silence stays silence
    return Math.max(1, Math.min(MOST, TARGET / loud));
  }

  /** the sum of the sounds, kept under full scale: as it is up to KNEE, then bent so that it never gets to TOP */
  static float limit(float v) {
    float a = v < 0 ? -v : v;
    if (a <= KNEE) return v;
    float over = (a - KNEE) / (TOP - KNEE);
    float y = KNEE + (TOP - KNEE) * over / (1 + over);
    return v < 0 ? -y : y;
  }
}
