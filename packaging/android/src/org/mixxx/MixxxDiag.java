package org.mixxx;

import android.content.Context;
import android.os.Environment;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileWriter;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.List;

/**
 * Writes a short audio/MIDI report to /sdcard/NahualDeck/audio_diag.txt a few times after
 * start. It lets the routing be checked afterwards even when the phone cannot be
 * attached to the computer (a USB audio device uses the same port).
 */
public class MixxxDiag {
    private static final String TAG = "MixxxDiag";
    private static boolean started = false;

    public static synchronized void start(Context ctx) {
        if (started) {
            return;
        }
        started = true;
        Thread t = new Thread(new Runnable() {
            @Override
            public void run() {
                for (int i = 0; i < 20; i++) {
                    try {
                        Thread.sleep(i == 0 ? 15000 : 30000);
                    } catch (InterruptedException e) {
                        return;
                    }
                    write();
                }
            }
        }, "MixxxDiag");
        t.setDaemon(true);
        t.start();
    }

    private static void write() {
        try {
            Process p = Runtime.getRuntime().exec(new String[] {"logcat", "-d", "-v", "time"});
            BufferedReader r = new BufferedReader(new InputStreamReader(p.getInputStream()));
            List<String> keep = new ArrayList<>();
            int disconnects = 0;
            String line;
            while ((line = r.readLine()) != null) {
                if (line.contains("setDisconnected setting")) {
                    disconnects++;
                }
                if (line.contains("audio routing") || line.contains("audio output device")
                        || line.contains("MixxxAudio") || line.contains("MixxxMidi")
                        || line.contains("onAudioDeviceUpdate") || line.contains("Open output stream")
                        || line.contains("ErrorDisconnected") || line.contains("AndroidMidi")
                        || line.contains("DDJ")) {
                    keep.add(line);
                    if (keep.size() > 300) {
                        keep.remove(0);
                    }
                }
            }
            File dir = new File(Environment.getExternalStorageDirectory(), "NahualDeck");
            dir.mkdirs();
            FileWriter w = new FileWriter(new File(dir, "audio_diag.txt"), false);
            w.write("disconnect_events=" + disconnects + "\n");
            for (String s : keep) {
                w.write(s + "\n");
            }
            w.close();
        } catch (Exception e) {
            Log.w(TAG, "diag failed: " + e);
        }
    }
}
