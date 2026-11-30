package javax.microedition.rms;

import java.util.ArrayList;
import java.util.HashMap;

public class RecordStore {
    private static final HashMap<String, RecordStore> stores = new HashMap<>();
    private final ArrayList<byte[]> records = new ArrayList<>();

    public static RecordStore openRecordStore(String name, boolean createIfNecessary) throws Exception {
        RecordStore rs = stores.get(name);
        if (rs == null) {
            if (!createIfNecessary) throw new Exception("No store");
            rs = new RecordStore();
            stores.put(name, rs);
        }
        return rs;
    }

    public int getNumRecords() { return records.size(); }
    public int addRecord(byte[] data, int offset, int numBytes) {
        byte[] copy = new byte[numBytes];
        System.arraycopy(data, offset, copy, 0, numBytes);
        records.add(copy);
        return records.size();
    }
    public byte[] getRecord(int id) throws Exception {
        if (id < 1 || id > records.size()) throw new Exception("Bad id");
        return records.get(id - 1);
    }
    public void setRecord(int id, byte[] data, int offset, int numBytes) throws Exception {
        byte[] copy = new byte[numBytes];
        System.arraycopy(data, offset, copy, 0, numBytes);
        while (records.size() < id) records.add(new byte[0]);
        records.set(id - 1, copy);
    }
    public void closeRecordStore() {}
    public static void deleteRecordStore(String name) { stores.remove(name); }
}
