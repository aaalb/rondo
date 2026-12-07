package rondo.midp.tool;

import java.io.*;
import java.util.zip.*;

/**
 * Makes a game's class files ready for Dalvik, before they are turned into dex: every call of
 * Class.getResourceAsStream becomes a call of rondo.midp.Res.open(Class, String), which is the same
 * operands (the class, the name) and the same result. Plain Java with no libraries, so the Y1 can run it
 * too. Jar in, jar out; entries that aren't classes are copied as they are.
 *
 *   java rondo.midp.tool.Patcher <in.jar> <out.jar>
 */
public final class Patcher {
  private static final String RES = "rondo/midp/Res";
  private static final String OPEN = "(Ljava/lang/Class;Ljava/lang/String;)Ljava/io/InputStream;";

  private Patcher() {}

  public static void main(String[] a) throws IOException {
    patchJar(new File(a[0]), new File(a[1]), false);
  }

  /** classesOnly: the class files alone (what the dexer is given: a game's other files stay in its jar) */
  public static void patchJar(File jar, File to, boolean classesOnly) throws IOException {
    ZipFile in = new ZipFile(jar);
    ZipOutputStream out = new ZipOutputStream(new BufferedOutputStream(new FileOutputStream(to)));
    int patched = 0, sites = 0;
    for (java.util.Enumeration<? extends ZipEntry> e = in.entries(); e.hasMoreElements();) {
      ZipEntry entry = e.nextElement();
      boolean isClass = entry.getName().endsWith(".class");
      if (classesOnly && !isClass) continue;
      byte[] data = readAll(in.getInputStream(entry));
      if (isClass) {
        int[] n = new int[1];
        byte[] p = patch(data, n);
        if (n[0] > 0) {
          data = p;
          patched++;
          sites += n[0];
        }
      }
      out.putNextEntry(new ZipEntry(entry.getName()));
      out.write(data);
      out.closeEntry();
    }
    out.close();
    in.close();
    System.out.println("patched " + sites + " calls in " + patched + " classes");
  }

  private static byte[] readAll(InputStream in) throws IOException {
    ByteArrayOutputStream b = new ByteArrayOutputStream();
    byte[] buf = new byte[8192];
    int n;
    while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
    in.close();
    return b.toByteArray();
  }

  private static int u2(byte[] b, int at) {
    return (b[at] & 255) << 8 | (b[at + 1] & 255);
  }

  private static int u4(byte[] b, int at) {
    return u2(b, at) << 16 | u2(b, at + 2);
  }

  /** the class with its getResourceAsStream calls redirected; n[0] says how many */
  static byte[] patch(byte[] c, int[] n) {
    if (u4(c, 0) != 0xCAFEBABE) return c;
    int count = u2(c, 8);
    int[] at = new int[count];  // each entry's offset
    int p = 10;
    for (int i = 1; i < count; i++) {
      at[i] = p;
      int tag = c[p] & 255;
      switch (tag) {
        case 1: p += 3 + u2(c, p + 1); break;
        case 3: case 4: case 9: case 10: case 11: case 12: case 17: case 18: p += 5; break;
        case 5: case 6: p += 9; i++; break;
        case 7: case 8: case 16: case 19: case 20: p += 3; break;
        case 15: p += 4; break;
        default: return c;  // not a constant pool we know
      }
    }
    int poolEnd = p;
    int target = -1;
    for (int i = 1; i < count; i++) {
      if ((c[at[i]] & 255) != 10) continue;  // a Methodref
      int cls = u2(c, at[i] + 1), nat = u2(c, at[i] + 3);
      if (name(c, at, cls).equals("java/lang/Class") && utf(c, at, u2(c, at[nat] + 1)).equals("getResourceAsStream")
          && utf(c, at, u2(c, at[nat] + 3)).equals("(Ljava/lang/String;)Ljava/io/InputStream;")) {
        target = i;
        break;
      }
    }
    if (target < 0) return c;
    int codeIdx = -1;  // the pool's "Code": the attribute whose bytes are walked
    for (int i = 1; i < count && codeIdx < 0; i++)
      if ((c[at[i]] & 255) == 1 && utf(c, at, i).equals("Code")) codeIdx = i;
    if (codeIdx < 0) return c;
    // five entries appended: the new class's name, the class, the method's name, its type, the name-and-type
    // (the Methodref keeps its place, so every instruction that names it needs only its opcode changed)
    ByteArrayOutputStream extra = new ByteArrayOutputStream();
    DataOutputStream d = new DataOutputStream(extra);
    try {
      int first = count;
      d.writeByte(1); d.writeUTF(RES);          // first
      d.writeByte(7); d.writeShort(first);      // first + 1: Class
      d.writeByte(1); d.writeUTF("open");       // first + 2
      d.writeByte(1); d.writeUTF(OPEN);         // first + 3
      d.writeByte(12); d.writeShort(first + 2); d.writeShort(first + 3);  // first + 4
      d.flush();
      byte[] body = c.clone();
      body[at[target] + 1] = (byte) ((first + 1) >> 8);
      body[at[target] + 2] = (byte) (first + 1);
      body[at[target] + 3] = (byte) ((first + 4) >> 8);
      body[at[target] + 4] = (byte) (first + 4);
      n[0] = flip(body, poolEnd, target, codeIdx);
      byte[] out = new byte[body.length + extra.size()];
      System.arraycopy(body, 0, out, 0, poolEnd);
      System.arraycopy(extra.toByteArray(), 0, out, poolEnd, extra.size());
      System.arraycopy(body, poolEnd, out, poolEnd + extra.size(), body.length - poolEnd);
      out[8] = (byte) ((count + 5) >> 8);
      out[9] = (byte) (count + 5);
      return out;
    } catch (IOException e) {
      return c;
    }
  }

  private static String utf(byte[] c, int[] at, int i) {
    try {
      return new DataInputStream(new ByteArrayInputStream(c, at[i] + 1, u2(c, at[i] + 1) + 2)).readUTF();
    } catch (IOException e) {
      return "";
    }
  }

  private static String name(byte[] c, int[] at, int classIndex) {
    return utf(c, at, u2(c, at[classIndex] + 1));
  }

  /** every invokevirtual of the constant becomes invokestatic; how many */
  private static int flip(byte[] c, int p, int target, int codeIdx) {
    p += 6;                 // access, this, super
    p += 2 + 2 * u2(c, p);  // interfaces
    int found = 0;
    for (int part = 0; part < 2; part++) {  // fields, then methods
      int members = u2(c, p);
      p += 2;
      for (int m = 0; m < members; m++) {
        p += 6;
        int attrs = u2(c, p);
        p += 2;
        for (int k = 0; k < attrs; k++) {
          int len = u4(c, p + 2);
          // Code: max_stack, max_locals, code_length, the code
          if (part == 1 && u2(c, p) == codeIdx) found += walk(c, p + 6 + 8, u4(c, p + 6 + 4), target);
          p += 6 + len;
        }
      }
    }
    return found;
  }

  /** The bytecode instruction by instruction (a byte that looks like an opcode inside an operand isn't one). */
  private static int walk(byte[] c, int start, int length, int target) {
    int found = 0, end = start + length, p = start;
    while (p < end) {
      int op = c[p] & 255;
      if (op == 0xb6 && u2(c, p + 1) == target) {  // invokevirtual
        c[p] = (byte) 0xb8;                       // invokestatic
        found++;
      }
      p += size(c, p, start, op);
    }
    return found;
  }

  private static int size(byte[] c, int p, int start, int op) {
    switch (op) {
      case 0xaa: {  // tableswitch: padded to 4 from the code's start, default, low, high, offsets
        int q = start + ((p - start + 4) & ~3);
        return q + 12 + 4 * (u4(c, q + 8) - u4(c, q + 4) + 1) - p;
      }
      case 0xab: {  // lookupswitch: padded, default, pairs, then the pairs
        int q = start + ((p - start + 4) & ~3);
        return q + 8 + 8 * u4(c, q + 4) - p;
      }
      case 0xc4: return (c[p + 1] & 255) == 0x84 ? 6 : 4;  // wide: iinc takes two more bytes
      case 0x10: case 0x12: case 0x15: case 0x16: case 0x17: case 0x18: case 0x19: case 0x36: case 0x37: case 0x38: case 0x39:
      case 0x3a: case 0xa9: case 0xbc: return 2;
      case 0x11: case 0x13: case 0x14: case 0x84: case 0xb2: case 0xb3: case 0xb4: case 0xb5: case 0xb6: case 0xb7: case 0xb8:
      case 0xbb: case 0xbd: case 0xc0: case 0xc1: case 0xc6: case 0xc7: return 3;
      case 0xc5: return 4;  // multianewarray
      case 0xb9: case 0xba: case 0xc8: case 0xc9: return 5;  // invokeinterface, invokedynamic, goto_w, jsr_w
      default: return op >= 0x99 && op <= 0xa8 ? 3 : 1;      // the branches take two, everything else is the opcode alone
    }
  }
}
