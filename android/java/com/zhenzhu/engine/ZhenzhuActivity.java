package com.zhenzhu.engine;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.ContentValues;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.provider.MediaStore;
import android.text.InputFilter;
import android.provider.Settings;
import android.util.DisplayMetrics;
import android.util.Log;
import android.os.VibrationAttributes;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.view.DisplayCutout;
import android.view.SurfaceHolder;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * NativeActivity plus the few things the engine needs from Java. The native side calls the
 * zz* methods through JNI (engine/platform/AndroidBridge.cpp) from the game thread; anything
 * that touches views is posted to the UI thread.
 */
public class ZhenzhuActivity extends NativeActivity {
    private static final String TAG = "Zhenzhu";

    // Text input dialog: 0 idle, 1 pending, 2 done, 3 cancelled
    private volatile int    textState  = 0;
    private volatile String textResult = "";

    // Safe insets (px), updated on the UI thread whenever the window insets change.
    private volatile int[] safeInsets = {0, 0, 0, 0};

    // Surface held back until it has the requested orientation (see surfaceCreated).
    private static final long ORIENTATION_WAIT_MS = 500;
    private final Handler     uiHandler      = new Handler(Looper.getMainLooper());
    private SurfaceHolder     pendingSurface = null;
    private boolean           nativeSurface  = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (Build.VERSION.SDK_INT >= 28) {
            // Draw into the cutout area too; the engine keeps UI out of it via safe insets.
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        View decor = getWindow().getDecorView();
        decor.setOnApplyWindowInsetsListener((v, insets) -> {
            updateSafeInsets(insets);
            return v.onApplyWindowInsets(insets);
        });
        hideSystemBars();
    }

    // ── Surface orientation guard ───────────────────────────────────────────
    // raylib 5.0 sizes its framebuffer once, from the first surface it gets, and never
    // follows a resize. When the app is launched with the phone held upright, the first
    // surface can still be portrait for a moment before the rotation to landscape lands, and
    // the whole app then renders into a portrait buffer stretched over a landscape screen.
    // So the surface is handed to native code only once its shape matches the requested
    // orientation (or after ORIENTATION_WAIT_MS, so a mismatch can never hang the app).

    private boolean wrongShape(SurfaceHolder holder) {
        android.graphics.Rect r = holder.getSurfaceFrame();
        int w = r.width(), h = r.height();
        if (w <= 0 || h <= 0) return true;
        int o = getRequestedOrientation();
        boolean wantLandscape = o == ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE
                || o == ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                || o == ActivityInfo.SCREEN_ORIENTATION_REVERSE_LANDSCAPE
                || o == ActivityInfo.SCREEN_ORIENTATION_USER_LANDSCAPE;
        boolean wantPortrait = o == ActivityInfo.SCREEN_ORIENTATION_PORTRAIT
                || o == ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
                || o == ActivityInfo.SCREEN_ORIENTATION_REVERSE_PORTRAIT
                || o == ActivityInfo.SCREEN_ORIENTATION_USER_PORTRAIT;
        return (wantLandscape && h > w) || (wantPortrait && w > h);
    }

    private void handOverSurface(SurfaceHolder holder) {
        if (nativeSurface || holder != pendingSurface) return;
        pendingSurface = null;
        nativeSurface  = true;
        android.graphics.Rect r = holder.getSurfaceFrame();
        Log.i(TAG, "surface handed to native: " + r.width() + "x" + r.height());
        super.surfaceCreated(holder);
        super.surfaceChanged(holder, android.graphics.PixelFormat.RGBA_8888, r.width(), r.height());
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        if (!wrongShape(holder)) {
            nativeSurface = true;
            super.surfaceCreated(holder);
            return;
        }
        android.graphics.Rect r = holder.getSurfaceFrame();
        Log.i(TAG, "surface " + r.width() + "x" + r.height() + " has the wrong orientation, waiting");
        pendingSurface = holder;
        uiHandler.postDelayed(() -> handOverSurface(holder), ORIENTATION_WAIT_MS);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (nativeSurface) { super.surfaceChanged(holder, format, width, height); return; }
        if (holder == pendingSurface && !wrongShape(holder)) handOverSurface(holder);
    }

    @Override
    public void surfaceRedrawNeeded(SurfaceHolder holder) {
        if (nativeSurface) super.surfaceRedrawNeeded(holder);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        if (holder == pendingSurface) pendingSurface = null;
        if (nativeSurface) {
            nativeSurface = false;
            super.surfaceDestroyed(holder);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemBars();   // dialogs and the keyboard bring the bars back
            WindowInsets wi = getWindow().getDecorView().getRootWindowInsets();
            if (wi != null) updateSafeInsets(wi);
        }
    }

    @SuppressWarnings("deprecation")
    private void hideSystemBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                  | View.SYSTEM_UI_FLAG_FULLSCREEN
                  | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                  | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                  | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                  | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
        }
    }

    private void updateSafeInsets(WindowInsets wi) {
        int[] r = {0, 0, 0, 0};
        if (Build.VERSION.SDK_INT >= 30) {
            // Cutout always; system bars only while visible (hidden in immersive mode).
            android.graphics.Insets cut  = wi.getInsets(WindowInsets.Type.displayCutout());
            android.graphics.Insets bars = wi.getInsets(WindowInsets.Type.systemBars());
            r = new int[] { Math.max(cut.left, bars.left), Math.max(cut.top, bars.top),
                            Math.max(cut.right, bars.right), Math.max(cut.bottom, bars.bottom) };
        } else if (Build.VERSION.SDK_INT >= 28) {
            DisplayCutout dc = wi.getDisplayCutout();
            if (dc != null)
                r = new int[] { dc.getSafeInsetLeft(), dc.getSafeInsetTop(),
                                dc.getSafeInsetRight(), dc.getSafeInsetBottom() };
        }
        safeInsets = r;
    }

    // ── Called from native code ─────────────────────────────────────────────

    public int zzBridgeVersion() { return 1; }

    public int[] zzSafeInsets() { return safeInsets.clone(); }

    public String zzDeviceInfo() {
        DisplayMetrics dm = getResources().getDisplayMetrics();
        return Build.MANUFACTURER + " " + Build.MODEL
             + " | Android " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ")"
             + " | " + dm.widthPixels + "x" + dm.heightPixels + " px, "
             + dm.densityDpi + " dpi (density " + dm.density + ")";
    }

    public boolean zzShareText(final String subject, final String text) {
        runOnUiThread(() -> {
            try {
                Intent send = new Intent(Intent.ACTION_SEND);
                send.setType("text/plain");
                send.putExtra(Intent.EXTRA_SUBJECT, subject);
                send.putExtra(Intent.EXTRA_TEXT, text);
                startActivity(Intent.createChooser(send, subject));
            } catch (Exception e) {
                Log.e(TAG, "share failed", e);
            }
        });
        return true;
    }

    public String zzExternalFilesDir() {
        File d = getExternalFilesDir(null);
        return d != null ? d.getAbsolutePath() : "";
    }

    /** Saves to the app's external files dir (adb pull) and to public Downloads (Android 10+). */
    public String zzSaveToDownloads(String name, String text) {
        byte[] data  = text.getBytes(StandardCharsets.UTF_8);
        String where = "";

        try {
            File dir = getExternalFilesDir(null);
            if (dir != null) {
                File f = new File(dir, name);
                try (FileOutputStream os = new FileOutputStream(f)) { os.write(data); }
                where = f.getAbsolutePath();
            }
        } catch (Exception e) {
            Log.e(TAG, "save to external files dir failed", e);
        }

        if (Build.VERSION.SDK_INT >= 29) {
            try {
                ContentValues v = new ContentValues();
                v.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
                v.put(MediaStore.MediaColumns.MIME_TYPE, "text/plain");
                v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
                Uri uri = getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, v);
                if (uri != null) {
                    try (OutputStream os = getContentResolver().openOutputStream(uri)) {
                        if (os != null) os.write(data);
                    }
                    where = "Downloads/" + name;
                }
            } catch (Exception e) {
                Log.e(TAG, "save to Downloads failed", e);
            }
        }
        return where;
    }

    public void zzRequestTextInput(final String title, final String initial, final int maxLength) {
        textState  = 1;
        textResult = "";
        runOnUiThread(() -> {
            final EditText edit = new EditText(this);
            edit.setSingleLine(true);
            edit.setText(initial);
            edit.setSelection(initial.length());
            edit.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            if (maxLength > 0) edit.setFilters(new InputFilter[] { new InputFilter.LengthFilter(maxLength) });

            final AlertDialog dialog = new AlertDialog.Builder(this)
                    .setTitle(title)
                    .setView(edit)
                    .setPositiveButton(android.R.string.ok, (d, w) -> textDone(edit.getText().toString()))
                    .setNegativeButton(android.R.string.cancel, (d, w) -> textCancel())
                    .setOnCancelListener(d -> textCancel())
                    .create();
            edit.setOnEditorActionListener((v, actionId, ev) -> {
                if (actionId == EditorInfo.IME_ACTION_DONE) {
                    textDone(edit.getText().toString());
                    dialog.dismiss();
                    return true;
                }
                return false;
            });
            if (dialog.getWindow() != null)
                dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
            dialog.show();
            edit.requestFocus();
        });
    }

    private void textDone(String s) {
        android.util.Log.i("ZhenzhuActivity", "text dialog: OK, " + s.length() + " chars (state " + textState + ")");
        if (textState == 1) { textResult = s; textState = 2; }
    }
    private void textCancel() {
        android.util.Log.i("ZhenzhuActivity", "text dialog: cancelled (state " + textState + ")");
        if (textState == 1) { textState = 3; }
    }

    public int zzTextInputState() { return textState; }

    // ── Touch feedback / language ───────────────────────────────────────────────

    // Touch feedback goes to the vibrator directly, not View.performHapticFeedback: on phones with a
    // basic motor (no predefined effects, e.g. Galaxy A17) the system answers KEYBOARD_TAP etc.
    // with "ignored_unsupported" and nothing is felt. Predefined click effects where the motor has
    // them, otherwise a short one-shot buzz, which every motor can play. Usage TOUCH (API 33+)
    // makes the system apply the user's touch-feedback on/off and intensity settings.
    private static final int[] HAPTIC_EFFECT = {
        VibrationEffect.EFFECT_CLICK, VibrationEffect.EFFECT_HEAVY_CLICK, VibrationEffect.EFFECT_TICK };
    // Fallback one-shots: tap, heavy, tick. A basic (ERM) motor has no strength control, only
    // length: on a Galaxy A17 25 ms was not felt, 50 ms was clear, 40 ms is the lighter middle.
    private static final int[] HAPTIC_MS = { 40, 60, 30 };

    @SuppressWarnings("deprecation")
    private Vibrator vibrator() {
        Vibrator vib;
        if (Build.VERSION.SDK_INT >= 31) {
            VibratorManager vm = (VibratorManager) getSystemService(VIBRATOR_MANAGER_SERVICE);
            vib = vm != null ? vm.getDefaultVibrator() : null;
        } else {
            vib = (Vibrator) getSystemService(VIBRATOR_SERVICE);
        }
        return (vib != null && vib.hasVibrator()) ? vib : null;
    }

    public void zzHaptic(int kind) {
        Vibrator vib = vibrator();
        if (vib == null) return;
        int k = (kind >= 0 && kind < HAPTIC_MS.length) ? kind : 0;
        if (Build.VERSION.SDK_INT < 33 &&
            Settings.System.getInt(getContentResolver(), Settings.System.HAPTIC_FEEDBACK_ENABLED, 1) == 0)
            return;   // 33+: usage TOUCH below applies this setting
        VibrationEffect e = null;
        if (Build.VERSION.SDK_INT >= 30 &&
            vib.areAllEffectsSupported(HAPTIC_EFFECT[k]) == Vibrator.VIBRATION_EFFECT_SUPPORT_YES)
            e = VibrationEffect.createPredefined(HAPTIC_EFFECT[k]);
        if (e == null) e = VibrationEffect.createOneShot(HAPTIC_MS[k], VibrationEffect.DEFAULT_AMPLITUDE);
        if (Build.VERSION.SDK_INT >= 33)
            vib.vibrate(e, VibrationAttributes.createForUsage(VibrationAttributes.USAGE_TOUCH));
        else
            vib.vibrate(e);
    }

    public void zzVibrate(int ms) {
        Vibrator vib = vibrator();
        if (vib == null) return;
        vib.vibrate(VibrationEffect.createOneShot(ms, VibrationEffect.DEFAULT_AMPLITUDE));
    }

    public String zzLanguage() {
        return Locale.getDefault().getLanguage();
    }

    public String zzTakeTextInput() {
        String r = textResult;
        textResult = "";
        textState  = 0;
        return r;
    }
}
