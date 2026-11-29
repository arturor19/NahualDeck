package org.mixxx;

import android.content.Context;
import android.media.midi.MidiDevice;
import android.media.midi.MidiDeviceInfo;
import android.media.midi.MidiInputPort;
import android.media.midi.MidiManager;
import android.media.midi.MidiOutputPort;
import android.media.midi.MidiReceiver;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;

import java.io.IOException;
import java.util.Arrays;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/**
 * Thin bridge between android.media.midi and Mixxx's native MIDI controller
 * backend (AndroidMidiController). USB class-compliant controllers such as the
 * Pioneer DDJ-FLX4 are exposed by the system MidiManager without any extra
 * permission prompt.
 */
public class MixxxMidi {
    private static final String TAG = "MixxxMidi";

    // Implemented in C++ (androidmidicontroller.cpp)
    private static native void onMidiBytes(String deviceName, byte[] data);

    private static class Session {
        MidiDevice device;
        MidiOutputPort output; // device -> Mixxx
        MidiInputPort input;   // Mixxx -> device
    }

    private static final Map<String, Session> sessions = new ConcurrentHashMap<>();
    // devices Mixxx wants open: reopened by themselves when the USB device comes back
    private static final Set<String> wanted = ConcurrentHashMap.newKeySet();
    private static final Set<String> reopening = ConcurrentHashMap.newKeySet();
    private static boolean callbackRegistered = false;
    private static HandlerThread thread;
    private static Handler handler;

    private static synchronized Handler getHandler() {
        if (handler == null) {
            thread = new HandlerThread("MixxxMidi");
            thread.start();
            handler = new Handler(thread.getLooper());
        }
        return handler;
    }

    private static String nameOf(MidiDeviceInfo info) {
        Bundle p = info.getProperties();
        String n = p.getString(MidiDeviceInfo.PROPERTY_NAME);
        if (n == null || n.isEmpty()) {
            n = p.getString(MidiDeviceInfo.PROPERTY_PRODUCT);
        }
        if (n == null || n.isEmpty()) {
            n = "MIDI device " + info.getId();
        }
        return n;
    }

    private static MidiManager manager(Context ctx) {
        return (MidiManager) ctx.getSystemService(Context.MIDI_SERVICE);
    }

    /** Returns the names of the connected hardware MIDI devices, one per line. */
    /** True if a MIDI device whose name contains {@code part} is plugged in right now. */
    public static boolean hasDevice(Context ctx, String part) {
        MidiManager m = manager(ctx);
        if (m == null) {
            return false;
        }
        for (MidiDeviceInfo info : m.getDevices()) {
            if (info.getType() != MidiDeviceInfo.TYPE_VIRTUAL && nameOf(info).contains(part)) {
                return true;
            }
        }
        return false;
    }

    public static String listDevices(Context ctx) {
        MidiManager m = manager(ctx);
        if (m == null) {
            Log.w(TAG, "No MidiManager available");
            return "";
        }
        StringBuilder sb = new StringBuilder();
        for (MidiDeviceInfo info : m.getDevices()) {
            if (info.getType() == MidiDeviceInfo.TYPE_VIRTUAL) {
                continue;
            }
            Log.i(TAG, "MIDI device: " + nameOf(info) + " in=" + info.getInputPortCount()
                            + " out=" + info.getOutputPortCount());
            if (sb.length() > 0) {
                sb.append('\n');
            }
            sb.append(nameOf(info));
        }
        return sb.toString();
    }

    public static boolean open(Context ctx, final String name) {
        wanted.add(name);
        registerCallback(ctx);
        return openSession(ctx, name);
    }

    /** Watches the USB MIDI devices: a controller that drops off the bus is reopened when it returns. */
    private static synchronized void registerCallback(final Context ctx) {
        if (callbackRegistered) {
            return;
        }
        final MidiManager m = manager(ctx);
        if (m == null) {
            return;
        }
        final Context appCtx = ctx.getApplicationContext() != null ? ctx.getApplicationContext() : ctx;
        m.registerDeviceCallback(new MidiManager.DeviceCallback() {
            @Override
            public void onDeviceRemoved(MidiDeviceInfo info) {
                String name = nameOf(info);
                Log.i(TAG, "Device removed: " + name);
                dropSession(name);
            }

            @Override
            public void onDeviceAdded(MidiDeviceInfo info) {
                final String name = nameOf(info);
                Log.i(TAG, "Device added: " + name);
                if (!wanted.contains(name) || sessions.containsKey(name)) {
                    return;
                }
                reopenLater(appCtx, name);
            }
        }, getHandler());
        callbackRegistered = true;
    }

    /** Forgets the session of a device that is gone, without forgetting that Mixxx wants it. */
    private static void dropSession(String name) {
        Session s = sessions.remove(name);
        if (s == null) {
            return;
        }
        try {
            if (s.output != null) {
                s.output.close();
            }
            if (s.input != null) {
                s.input.close();
            }
            s.device.close();
        } catch (IOException e) {
            // the device is already gone
        }
    }

    /** The USB device often shows up twice in a row while it enumerates: try a few times. */
    private static void reopenLater(final Context ctx, final String name) {
        if (!reopening.add(name)) {
            return;
        }
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    for (int attempt = 0; attempt < 8 && wanted.contains(name); attempt++) {
                        try {
                            Thread.sleep(attempt == 0 ? 1500 : 1000);
                        } catch (InterruptedException e) {
                            return;
                        }
                        if (sessions.containsKey(name)) {
                            return;
                        }
                        if (openSession(ctx, name)) {
                            Log.i(TAG, "Reopened " + name + " after it came back");
                            return;
                        }
                    }
                } finally {
                    reopening.remove(name);
                }
            }
        }, "MixxxMidiReopen").start();
    }

    private static boolean openSession(Context ctx, final String name) {
        if (sessions.containsKey(name)) {
            return true;
        }
        MidiManager m = manager(ctx);
        if (m == null) {
            return false;
        }
        MidiDeviceInfo found = null;
        for (MidiDeviceInfo info : m.getDevices()) {
            if (nameOf(info).equals(name)) {
                found = info;
                break;
            }
        }
        if (found == null) {
            Log.w(TAG, "Device not found: " + name);
            return false;
        }

        final MidiDeviceInfo devInfo = found;
        final MidiDevice[] opened = new MidiDevice[1];
        final CountDownLatch latch = new CountDownLatch(1);
        m.openDevice(devInfo, new MidiManager.OnDeviceOpenedListener() {
            @Override
            public void onDeviceOpened(MidiDevice device) {
                opened[0] = device;
                latch.countDown();
            }
        }, getHandler());
        try {
            if (!latch.await(5, TimeUnit.SECONDS) || opened[0] == null) {
                Log.w(TAG, "Could not open " + name);
                return false;
            }
        } catch (InterruptedException e) {
            return false;
        }

        Session s = new Session();
        s.device = opened[0];
        if (devInfo.getOutputPortCount() > 0) {
            s.output = s.device.openOutputPort(0);
            if (s.output != null) {
                s.output.connect(new MidiReceiver() {
                    @Override
                    public void onSend(byte[] msg, int offset, int count, long timestamp) {
                        onMidiBytes(name, Arrays.copyOfRange(msg, offset, offset + count));
                    }
                });
            }
        }
        if (devInfo.getInputPortCount() > 0) {
            s.input = s.device.openInputPort(0);
        }
        sessions.put(name, s);
        Log.i(TAG, "Opened " + name + " (receive=" + (s.output != null)
                        + ", send=" + (s.input != null) + ")");
        return s.output != null || s.input != null;
    }

    public static boolean send(String name, byte[] data) {
        Session s = sessions.get(name);
        if (s == null || s.input == null) {
            return false;
        }
        try {
            s.input.send(data, 0, data.length);
            return true;
        } catch (IOException e) {
            Log.w(TAG, "send failed: " + e);
            return false;
        }
    }

    public static void close(String name) {
        wanted.remove(name);
        Session s = sessions.remove(name);
        if (s == null) {
            return;
        }
        try {
            if (s.output != null) {
                s.output.close();
            }
            if (s.input != null) {
                s.input.close();
            }
            s.device.close();
        } catch (IOException e) {
            Log.w(TAG, "close failed: " + e);
        }
    }
}
