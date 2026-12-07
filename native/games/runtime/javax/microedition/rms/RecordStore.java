package javax.microedition.rms;

import java.io.*;
import java.util.Vector;
import rondo.midp.Host;

/**
 * Record stores as files in the game's own folder (rms/<name>.rs), each written whole to a .part and
 * renamed, so a save that is cut short leaves the one before it. Record ids are never reused, as MIDP says.
 */
public class RecordStore {
  private static final Vector open = new Vector();
  private final String name;
  private final File file;
  private final Vector records = new Vector();  // byte[] by id - 1; null: deleted
  private int opened = 0;
  private boolean closed = false;

  private RecordStore(String name, File file) {
    this.name = name;
    this.file = file;
  }

  private static File fileOf(String name) {
    StringBuffer safe = new StringBuffer();
    for (int i = 0; i < name.length(); i++) {
      char c = name.charAt(i);
      safe.append(Character.isLetterOrDigit(c) || c == '-' || c == '_' || c == '.' ? c : '_');
    }
    return new File(Host.dataDir(), "rms/" + safe + ".rs");
  }

  public static synchronized RecordStore openRecordStore(String recordStoreName, boolean createIfNecessary) throws RecordStoreException {
    if (recordStoreName == null || recordStoreName.length() == 0 || recordStoreName.length() > 32) throw new IllegalArgumentException();
    for (int i = 0; i < open.size(); i++) {
      RecordStore s = (RecordStore) open.elementAt(i);
      if (s.name.equals(recordStoreName)) {
        s.opened++;
        return s;
      }
    }
    File f = fileOf(recordStoreName);
    RecordStore s = new RecordStore(recordStoreName, f);
    if (f.exists()) {
      try {
        DataInputStream in = new DataInputStream(new BufferedInputStream(new FileInputStream(f)));
        try {
          int n = in.readInt();
          for (int i = 0; i < n; i++) {
            int len = in.readInt();
            if (len < 0) {
              s.records.addElement(null);
            } else {
              byte[] b = new byte[len];
              in.readFully(b);
              s.records.addElement(b);
            }
          }
        } finally {
          in.close();
        }
      } catch (IOException e) {
        throw new RecordStoreException(e.toString());
      }
    } else if (!createIfNecessary) {
      throw new RecordStoreNotFoundException(recordStoreName);
    } else {
      f.getParentFile().mkdirs();
      s.save();
    }
    s.opened = 1;
    open.addElement(s);
    Host.note("opened " + recordStoreName + ": " + s.records.size() + " records");
    return s;
  }

  public static synchronized void deleteRecordStore(String recordStoreName) throws RecordStoreException {
    for (int i = 0; i < open.size(); i++)
      if (((RecordStore) open.elementAt(i)).name.equals(recordStoreName)) throw new RecordStoreException("open");
    File f = fileOf(recordStoreName);
    if (!f.exists()) throw new RecordStoreNotFoundException(recordStoreName);
    f.delete();
  }

  public static String[] listRecordStores() {
    File[] all = new File(Host.dataDir(), "rms").listFiles();
    if (all == null) return null;
    Vector names = new Vector();
    for (int i = 0; i < all.length; i++) {
      String n = all[i].getName();
      if (n.endsWith(".rs")) names.addElement(n.substring(0, n.length() - 3));
    }
    String[] out = new String[names.size()];
    names.copyInto(out);
    return out.length == 0 ? null : out;
  }

  private synchronized void save() throws RecordStoreException {
    File part = new File(file.getPath() + ".part");
    try {
      FileOutputStream raw = new FileOutputStream(part);
      DataOutputStream out = new DataOutputStream(new BufferedOutputStream(raw));
      try {
        out.writeInt(records.size());
        for (int i = 0; i < records.size(); i++) {
          byte[] b = (byte[]) records.elementAt(i);
          out.writeInt(b == null ? -1 : b.length);
          if (b != null) out.write(b);
        }
        out.flush();
        raw.getFD().sync();
      } finally {
        out.close();
      }
      if (!part.renameTo(file)) throw new IOException("rename");
      int bytes = 0, sum = 0;
      for (int i = 0; i < records.size(); i++) {
        byte[] b = (byte[]) records.elementAt(i);
        if (b == null) continue;
        bytes += b.length;
        for (int k = 0; k < b.length; k++) sum = sum * 31 + b[k];
      }
      Host.note("saved " + name + ": " + records.size() + " records, " + bytes + " bytes, check " + Integer.toHexString(sum));
    } catch (IOException e) {
      throw new RecordStoreFullException(e.toString());
    }
  }

  private void check() throws RecordStoreNotOpenException {
    if (closed) throw new RecordStoreNotOpenException();
  }

  public synchronized void closeRecordStore() throws RecordStoreException {
    check();
    if (--opened > 0) return;
    closed = true;
    open.removeElement(this);
  }

  public String getName() throws RecordStoreNotOpenException {
    check();
    return name;
  }

  public synchronized int getNumRecords() throws RecordStoreNotOpenException {
    check();
    int n = 0;
    for (int i = 0; i < records.size(); i++) if (records.elementAt(i) != null) n++;
    return n;
  }

  public synchronized int getSize() throws RecordStoreNotOpenException {
    check();
    int n = 0;
    for (int i = 0; i < records.size(); i++) if (records.elementAt(i) != null) n += ((byte[]) records.elementAt(i)).length;
    return n;
  }

  public int getSizeAvailable() throws RecordStoreNotOpenException {
    check();
    return 1 << 20;
  }

  public long getLastModified() throws RecordStoreNotOpenException {
    check();
    return file.lastModified();
  }

  public int getVersion() throws RecordStoreNotOpenException {
    check();
    return 1;
  }

  public synchronized int getNextRecordID() throws RecordStoreNotOpenException {
    check();
    return records.size() + 1;
  }

  public synchronized int addRecord(byte[] data, int offset, int numBytes) throws RecordStoreException {
    check();
    byte[] b = new byte[numBytes];
    if (numBytes > 0) System.arraycopy(data, offset, b, 0, numBytes);
    records.addElement(b);
    save();
    return records.size();
  }

  public synchronized void deleteRecord(int recordId) throws RecordStoreException {
    check();
    get(recordId);
    records.setElementAt(null, recordId - 1);
    save();
  }

  private byte[] get(int recordId) throws InvalidRecordIDException {
    if (recordId < 1 || recordId > records.size() || records.elementAt(recordId - 1) == null) throw new InvalidRecordIDException();
    return (byte[]) records.elementAt(recordId - 1);
  }

  public synchronized int getRecordSize(int recordId) throws RecordStoreException {
    check();
    return get(recordId).length;
  }

  public synchronized int getRecord(int recordId, byte[] buffer, int offset) throws RecordStoreException {
    check();
    byte[] b = get(recordId);
    System.arraycopy(b, 0, buffer, offset, b.length);
    return b.length;
  }

  public synchronized byte[] getRecord(int recordId) throws RecordStoreException {
    check();
    byte[] b = get(recordId);
    byte[] copy = new byte[b.length];
    System.arraycopy(b, 0, copy, 0, b.length);
    return copy;
  }

  public synchronized void setRecord(int recordId, byte[] newData, int offset, int numBytes) throws RecordStoreException {
    check();
    get(recordId);
    byte[] b = new byte[numBytes];
    if (numBytes > 0) System.arraycopy(newData, offset, b, 0, numBytes);
    records.setElementAt(b, recordId - 1);
    save();
  }
}
