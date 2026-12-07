package javax.microedition.media;

import java.io.IOException;
import java.io.InputStream;
import rondo.midp.Sound;

public final class Manager {
  public static final String TONE_DEVICE_LOCATOR = "device://tone";

  private Manager() {}

  public static Player createPlayer(InputStream stream, String type) throws IOException, MediaException {
    return Sound.create(stream, type);
  }

  public static Player createPlayer(String locator) throws IOException, MediaException {
    throw new MediaException("no such media: " + locator);
  }

  public static void playTone(int note, int duration, int volume) throws MediaException {
    Sound.tone(note, duration, volume);
  }

  public static String[] getSupportedContentTypes(String protocol) {
    return new String[] {"audio/midi", "audio/sp-midi", "audio/x-wav", "audio/amr", "audio/mpeg"};
  }

  public static String[] getSupportedProtocols(String contentType) {
    return new String[] {"device"};
  }
}
