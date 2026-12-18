package org.lmms.android;

import android.content.pm.PackageInfo;
import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;
import android.system.Os;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.View;
import android.view.WindowManager;

import org.qtproject.qt.android.bindings.QtActivity;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * Prepares everything the native LMMS code needs before Qt starts:
 * environment variables, bundled data and the UI scale factor.
 */
public class LmmsActivity extends QtActivity {
    private static final String TAG = "LMMS";

    // The UI is laid out like on a desktop. These are the logical sizes (in dp)
    // that the automatic scale tries to fit onto the screen.
    private static final double DESIGN_LONG_DP = 1280.0;
    private static final double DESIGN_SHORT_DP = 720.0;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            prepareEnvironment();
        } catch (Throwable t) {
            // Never block start-up; native code has fallbacks.
            Log.e(TAG, "Environment preparation failed", t);
        }
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        enterImmersiveMode();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            enterImmersiveMode();
        }
    }

    @SuppressWarnings("deprecation")
    private void enterImmersiveMode() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        if (Build.VERSION.SDK_INT >= 28) {
            getWindow().getAttributes().layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
    }

    private void prepareEnvironment() throws Exception {
        File filesDir = getFilesDir();
        File external = getExternalFilesDir(null);
        File workDir = new File(external != null ? external : filesDir, "lmms");
        // Parent of the working dir must exist, LMMS creates the sub-folders itself.
        workDir.mkdirs();
        File dataDir = new File(filesDir, "lmms-data");

        Os.setenv("HOME", filesDir.getAbsolutePath(), true);
        Os.setenv("LMMS_ANDROID_FILES_DIR", filesDir.getAbsolutePath(), true);
        Os.setenv("LMMS_ANDROID_WORKDIR", workDir.getAbsolutePath() + "/", true);
        Os.setenv("LMMS_DATA_DIR", dataDir.getAbsolutePath(), true);
        Os.setenv("LMMS_PLUGIN_DIR", getApplicationInfo().nativeLibraryDir, true);

        extractDataIfNeeded(dataDir);

        Os.setenv("QT_SCALE_FACTOR_ROUNDING_POLICY", "PassThrough", true);
        Os.setenv("QT_SCALE_FACTOR", Double.toString(computeScale(filesDir)), true);
    }

    /** Reads "ui_scale.txt": a percentage, 0 (or missing) meaning automatic. */
    private double computeScale(File filesDir) {
        int percent = 0;
        File f = new File(filesDir, "ui_scale.txt");
        if (f.exists()) {
            try (BufferedReader r = new BufferedReader(new FileReader(f))) {
                String line = r.readLine();
                if (line != null) {
                    percent = Integer.parseInt(line.trim());
                }
            } catch (Exception e) {
                Log.w(TAG, "Bad ui_scale.txt", e);
            }
        }
        if (percent >= 25 && percent <= 400) {
            return percent / 100.0;
        }

        DisplayMetrics m = getResources().getDisplayMetrics();
        double wDp = m.widthPixels / (double) m.density;
        double hDp = m.heightPixels / (double) m.density;
        double longDp = Math.max(wDp, hDp);
        double shortDp = Math.min(wDp, hDp);
        double scale = Math.min(longDp / DESIGN_LONG_DP, shortDp / DESIGN_SHORT_DP);
        return Math.max(0.35, Math.min(2.5, scale));
    }

    private void extractDataIfNeeded(File dataDir) throws IOException {
        long stamp = 0;
        try {
            PackageInfo pi = getPackageManager().getPackageInfo(getPackageName(), 0);
            stamp = pi.lastUpdateTime;
        } catch (Exception ignored) {
        }
        File marker = new File(dataDir, ".extracted-" + stamp);
        if (marker.exists()) {
            return;
        }
        Log.i(TAG, "Extracting bundled data to " + dataDir);
        dataDir.mkdirs();
        copyAssetDir(getAssets(), "lmms-data", dataDir);
        // Remove stale markers from older installs, then write the current one.
        File[] old = dataDir.listFiles((d, name) -> name.startsWith(".extracted-"));
        if (old != null) {
            for (File o : old) {
                o.delete();
            }
        }
        marker.createNewFile();
    }

    private static void copyAssetDir(AssetManager am, String assetPath, File target) throws IOException {
        String[] children = am.list(assetPath);
        if (children == null || children.length == 0) {
            // A file (or an empty directory, which we ignore).
            target.getParentFile().mkdirs();
            try (InputStream in = am.open(assetPath); OutputStream out = new FileOutputStream(target)) {
                byte[] buf = new byte[64 * 1024];
                int n;
                while ((n = in.read(buf)) > 0) {
                    out.write(buf, 0, n);
                }
            } catch (IOException e) {
                // am.open() fails for empty directories; that is fine.
            }
            return;
        }
        target.mkdirs();
        for (String child : children) {
            copyAssetDir(am, assetPath + "/" + child, new File(target, child));
        }
    }
}
