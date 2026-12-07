package rondo.midp;

/** A game's sound as samples (16-bit, mono, Mixer.RATE), as MidiRender made it and Mixer plays it. */
final class Clip {
  final short[] samples;
  final int length;  // samples
  final int notes;   // where the last note ends: the sound's length as a phone counts it; the rest rings out
  final float gain;  // Voicing's

  Clip(short[] samples, int length, int notes, float gain) {
    this.samples = samples;
    this.length = length;
    this.notes = Math.min(notes, length);
    this.gain = gain;
  }
}
