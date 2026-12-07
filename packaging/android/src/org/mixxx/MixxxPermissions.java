package org.mixxx;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;
import java.util.Locale;

/**
 * First-start flow: terms of use, then access to the music files, then the microphone.
 * step() is called every time the activity is resumed and shows whatever is still missing.
 */
public class MixxxPermissions {
    // Raise this when the terms change, so that they are shown again.
    private static final int TERMS_VERSION = 1;

    private static final String PREFS = "nahualdeck_permissions";
    private static final String KEY_TERMS = "termsAccepted";
    private static final String KEY_RESCAN = "rescanPending";
    private static final String KEY_STORAGE_ASKED = "storageAsked";
    private static final String KEY_MIC_ASKED = "micAsked";
    private static final int REQUEST_STORAGE = 4201;
    private static final int REQUEST_MIC = 4202;

    private static final String TERMS_ES =
            "TÉRMINOS DE USO\n\n"
            + "1. Usa NahualDeck solo con música que tengas derecho a usar: tuya, comprada o con "
            + "licencia.\n"
            + "2. No uses esta aplicación con música descargada o copiada sin autorización del "
            + "titular de los derechos.\n"
            + "3. Reproducir o transmitir música en público puede requerir permisos o licencias "
            + "adicionales. Obtenerlos es tu responsabilidad.\n"
            + "4. La aplicación no proporciona, descarga ni verifica música. Tú eres responsable "
            + "de los archivos que cargas y del uso que les das.\n"
            + "5. La aplicación se ofrece tal cual, sin garantías.\n"
            + "6. Los nombres de equipos y programas de otras empresas son marcas de sus "
            + "dueños y se mencionan solo para indicar compatibilidad. NahualDeck no está "
            + "afiliado a ellos ni cuenta con su respaldo.\n\n"
            + "NahualDeck es software libre basado en Mixxx (licencia GPL). Este aviso no limita "
            + "los derechos que otorga esa licencia.";

    private static final String TERMS_EN =
            "TERMS OF USE\n\n"
            + "1. Use NahualDeck only with music you have the right to use: your own, purchased "
            + "or licensed.\n"
            + "2. Do not use this app with music downloaded or copied without the rights "
            + "holder's authorization.\n"
            + "3. Playing or streaming music in public may require additional permissions or "
            + "licenses. Obtaining them is your responsibility.\n"
            + "4. The app does not provide, download or verify music. You are responsible for "
            + "the files you load and how you use them.\n"
            + "5. The app is provided as is, without warranty.\n"
            + "6. Names of other companies' devices and programs are trademarks of their "
            + "owners, used only to describe compatibility. NahualDeck is not affiliated "
            + "with or endorsed by them.\n\n"
            + "NahualDeck is free software based on Mixxx (GPL license). This notice does not "
            + "limit the rights granted by that license.";

    private static AlertDialog sDialog;
    // "Not now" lasts until the app is started again
    private static boolean sStorageSkipped;
    private static boolean sStorageWasMissing;

    private static SharedPreferences prefs(Context context) {
        return context.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    public static boolean hasStorage(Context context) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return Environment.isExternalStorageManager();
        }
        return context.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
                == PackageManager.PERMISSION_GRANTED;
    }

    /** True once, on the first start with file access after a start without it. */
    public static boolean consumeRescanPending(Context context) {
        if (!hasStorage(context) || !prefs(context).getBoolean(KEY_RESCAN, false)) {
            return false;
        }
        prefs(context).edit().putBoolean(KEY_RESCAN, false).apply();
        return true;
    }

    public static void step(Activity activity) {
        if (activity.isFinishing() || (sDialog != null && sDialog.isShowing())) {
            return;
        }
        if (prefs(activity).getInt(KEY_TERMS, 0) < TERMS_VERSION) {
            showTerms(activity);
        } else if (!hasStorage(activity)) {
            sStorageWasMissing = true;
            prefs(activity).edit().putBoolean(KEY_RESCAN, true).apply();
            if (!sStorageSkipped) {
                showStorage(activity);
            }
        } else if (sStorageWasMissing) {
            // The library was opened without access to the files: start over.
            restart(activity);
        } else if (activity.checkSelfPermission(Manifest.permission.RECORD_AUDIO)
                        != PackageManager.PERMISSION_GRANTED
                && !prefs(activity).getBoolean(KEY_MIC_ASKED, false)) {
            prefs(activity).edit().putBoolean(KEY_MIC_ASKED, true).apply();
            activity.requestPermissions(
                    new String[] {Manifest.permission.RECORD_AUDIO}, REQUEST_MIC);
        }
    }

    private static AlertDialog.Builder builder(Activity activity) {
        return new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setCancelable(false);
    }

    private static void showTerms(Activity activity) {
        boolean spanish = Locale.getDefault().getLanguage().equals("es");
        String text = spanish ? TERMS_ES + "\n\n———\n\n" + TERMS_EN
                              : TERMS_EN + "\n\n———\n\n" + TERMS_ES;
        sDialog = builder(activity)
                          .setTitle("NahualDeck")
                          .setMessage(text)
                          .setPositiveButton("Acepto / I accept",
                                  (dialog, which) -> {
                                      prefs(activity)
                                              .edit()
                                              .putInt(KEY_TERMS, TERMS_VERSION)
                                              .apply();
                                      sDialog = null;
                                      step(activity);
                                  })
                          .setNegativeButton("Salir / Exit",
                                  (dialog, which) -> {
                                      activity.finishAndRemoveTask();
                                      System.exit(0);
                                  })
                          .show();
    }

    private static void showStorage(Activity activity) {
        String settingEs = Build.VERSION.SDK_INT >= Build.VERSION_CODES.R
                ? "«Acceso a todos los archivos»"
                : "el permiso de almacenamiento";
        String settingEn = Build.VERSION.SDK_INT >= Build.VERSION_CODES.R
                ? "\"All files access\""
                : "the storage permission";
        sDialog = builder(activity)
                          .setTitle("Acceso a tu música / Access to your music")
                          .setMessage("NahualDeck necesita " + settingEs
                                  + " para leer tus canciones.\n\n"
                                  + "NahualDeck needs " + settingEn + " to read your songs.")
                          .setPositiveButton("Dar permiso / Allow",
                                  (dialog, which) -> {
                                      sDialog = null;
                                      requestStorage(activity);
                                  })
                          .setNegativeButton("Ahora no / Not now",
                                  (dialog, which) -> {
                                      sDialog = null;
                                      sStorageSkipped = true;
                                  })
                          .show();
    }

    private static void requestStorage(Activity activity) {
        Uri app = Uri.parse("package:" + activity.getPackageName());
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                activity.startActivity(new Intent(
                        Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, app));
            } catch (android.content.ActivityNotFoundException e) {
                activity.startActivity(
                        new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
        } else if (prefs(activity).getBoolean(KEY_STORAGE_ASKED, false)
                && !activity.shouldShowRequestPermissionRationale(
                        Manifest.permission.WRITE_EXTERNAL_STORAGE)) {
            // denied for good: Android does not show its dialog again
            activity.startActivity(
                    new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, app));
        } else {
            prefs(activity).edit().putBoolean(KEY_STORAGE_ASKED, true).apply();
            activity.requestPermissions(new String[] {Manifest.permission.READ_EXTERNAL_STORAGE,
                                                Manifest.permission.WRITE_EXTERNAL_STORAGE},
                    REQUEST_STORAGE);
        }
    }

    private static void restart(Activity activity) {
        Intent launch =
                activity.getPackageManager().getLaunchIntentForPackage(activity.getPackageName());
        activity.startActivity(Intent.makeRestartActivityTask(launch.getComponent()));
        Runtime.getRuntime().exit(0);
    }
}
