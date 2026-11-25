package org.mixxx;

import android.content.Context;
import android.media.AudioDeviceInfo;
import android.media.AudioManager;
import android.util.Log;

/** Lists the audio output devices Android knows (type, name), for routing diagnostics. */
public class MixxxAudio {
    private static final String TAG = "MixxxAudio";

    private static String typeName(int type) {
        switch (type) {
        case AudioDeviceInfo.TYPE_BUILTIN_SPEAKER: return "speaker";
        case AudioDeviceInfo.TYPE_BUILTIN_EARPIECE: return "earpiece";
        case AudioDeviceInfo.TYPE_WIRED_HEADPHONES: return "wired_headphones";
        case AudioDeviceInfo.TYPE_WIRED_HEADSET: return "wired_headset";
        case AudioDeviceInfo.TYPE_BLUETOOTH_A2DP: return "bluetooth_a2dp";
        case AudioDeviceInfo.TYPE_BLUETOOTH_SCO: return "bluetooth_sco";
        case AudioDeviceInfo.TYPE_USB_DEVICE: return "usb_device";
        case AudioDeviceInfo.TYPE_USB_HEADSET: return "usb_headset";
        case AudioDeviceInfo.TYPE_USB_ACCESSORY: return "usb_accessory";
        case AudioDeviceInfo.TYPE_HDMI: return "hdmi";
        case AudioDeviceInfo.TYPE_LINE_ANALOG: return "line_analog";
        case AudioDeviceInfo.TYPE_BLE_HEADSET: return "ble_headset";
        case AudioDeviceInfo.TYPE_BLE_SPEAKER: return "ble_speaker";
        default: return "type_" + type;
        }
    }

    /**
     * Same as {@link #listOutputs} but without logging: used by the hot-plug watcher, which
     * polls every second or so. Lines are "type|productName|address" (no volatile ids).
     */
    public static String listOutputsSilent(Context ctx) {
        AudioManager am = (AudioManager) ctx.getSystemService(Context.AUDIO_SERVICE);
        if (am == null) {
            return "";
        }
        java.util.ArrayList<String> lines = new java.util.ArrayList<>();
        for (AudioDeviceInfo d : am.getDevices(AudioManager.GET_DEVICES_OUTPUTS)) {
            lines.add(typeName(d.getType()) + "|" + d.getProductName() + "|" + d.getAddress());
        }
        java.util.Collections.sort(lines);
        return android.text.TextUtils.join("\n", lines);
    }

    /** One line per output device: "id|type|productName|address". Also written to logcat. */
    public static String listOutputs(Context ctx) {
        AudioManager am = (AudioManager) ctx.getSystemService(Context.AUDIO_SERVICE);
        StringBuilder sb = new StringBuilder();
        if (am == null) {
            return "";
        }
        for (AudioDeviceInfo d : am.getDevices(AudioManager.GET_DEVICES_OUTPUTS)) {
            String line = d.getId() + "|" + typeName(d.getType()) + "|" + d.getProductName() + "|"
                    + d.getAddress();
            Log.i(TAG, "output device: " + line);
            if (sb.length() > 0) {
                sb.append('\n');
            }
            sb.append(line);
        }
        return sb.toString();
    }
}
