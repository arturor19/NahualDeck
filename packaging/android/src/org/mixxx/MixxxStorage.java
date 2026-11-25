package org.mixxx;

import android.content.Context;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import java.io.File;

/** Lists the removable storage volumes (USB sticks, SD cards) that are currently mounted. */
public class MixxxStorage {
    /**
     * @return the root path of every mounted removable volume, one per line (empty if none).
     *         An app cannot list /storage itself, so Android has to be asked.
     */
    public static String removableVolumes(Context context) {
        StringBuilder out = new StringBuilder();
        try {
            StorageManager sm = (StorageManager) context.getSystemService(Context.STORAGE_SERVICE);
            for (StorageVolume volume : sm.getStorageVolumes()) {
                if (!volume.isRemovable() || volume.isPrimary()) {
                    continue;
                }
                if (!Environment.MEDIA_MOUNTED.equals(volume.getState())) {
                    continue;
                }
                File dir = volume.getDirectory();
                if (dir != null) {
                    out.append(dir.getAbsolutePath()).append('\n');
                }
            }
        } catch (Exception e) {
            android.util.Log.w("mixxx", "removableVolumes failed: " + e);
        }
        return out.toString();
    }
}
