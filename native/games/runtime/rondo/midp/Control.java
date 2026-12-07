package rondo.midp;

import android.net.LocalServerSocket;
import android.net.LocalSocket;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;

/**
 * The line Rondo talks to the game on: a local socket the game listens on, in the abstract namespace
 * (no file). Lines from Rondo: "D <code>" and "U <code>" (a key down and up, as MIDP key codes), "P" and
 * "R" (pause and resume), "Q" (leave). Lines to Rondo: "X" (the game ended itself).
 */
final class Control {
  private static OutputStream out;

  private Control() {}

  static void serve(String name) throws IOException {
    LocalServerSocket server = new LocalServerSocket(name);
    final LocalSocket socket = server.accept();
    out = socket.getOutputStream();
    Thread t = new Thread(new Runnable() {
      public void run() {
        try {
          BufferedReader in = new BufferedReader(new InputStreamReader(socket.getInputStream(), "UTF-8"));
          String line;
          while ((line = in.readLine()) != null) handle(line);
        } catch (IOException e) {
          // Rondo is gone: so is the game
        }
        Host.exit();
      }
    }, "rondo-control");
    t.start();
  }

  static synchronized void send(String line) {
    try {
      if (out != null) {
        out.write((line + "\n").getBytes("UTF-8"));
        out.flush();
      }
    } catch (IOException e) {
      // the reader ends the game
    }
  }

  private static void handle(String line) {
    try {
      if (!line.startsWith("D ") && !line.startsWith("U ")) Host.note("told: " + line);
      if (line.startsWith("D ") || line.startsWith("U ")) {
        Screen.key(Integer.parseInt(line.substring(2).trim()), line.charAt(0) == 'D');
      } else if (line.equals("P")) {
        // Rondo holds the game (and stops its process): the sound waits and nothing is painted. The game isn't told:
        // a phone tells it when a call comes in, and the games show their own pause menu when they are given
        // back (Diamond Rush's: Resume, Restart, Help...), a second menu behind Rondo's card
        Sound.pauseAll();
        Screen.pause(true);
      } else if (line.equals("R")) {
        Screen.pause(false);
        Sound.resumeAll();
      } else if (line.equals("Q")) {
        try {
          Host.midlet.hostDestroy();
        } catch (Throwable t) {
          // leaving anyway
        }
        Host.exit();
      }
    } catch (Throwable t) {
      Host.log("control " + line + ": " + t);
    }
  }
}
