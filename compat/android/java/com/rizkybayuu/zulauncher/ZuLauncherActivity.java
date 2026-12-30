package com.rizkybayuu.zulauncher;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.provider.Settings;
import android.text.InputType;
import android.view.HapticFeedbackConstants;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.Toast;

import com.rizkybayuu.zumadeluxe.ZumaRunnerActivity;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;

public class ZuLauncherActivity extends Activity implements SurfaceHolder.Callback {
    private static final int REQ_LEGACY_STORAGE    = 1101;
    private static final int REQ_ALL_FILES         = 1102;
    private static final int REQ_OPEN_DOC_TREE       = 1103;
    private static final int REQ_OPEN_DOC_TREE_MOD   = 1104;
    private static final int REQ_OPEN_DOC_TREE_LUXOR = 1105;
    private static final int REQ_OPEN_DOC_MOD_FILE   = 1106;
    private static final int REQ_OPEN_DOC_ZC_FILE    = 1107;
    private static final int REQ_OPEN_DOC_ZLX_FILE   = 1108;
    private static final int REQ_OPEN_DOC_LUXOR_MJZ  = 1109;
    private static final String PREFS_NAME      = "zulauncher_prefs";
    private static final String KEY_LAST_DIR    = "last_game_dir";

    private SurfaceView surfaceView;
    private volatile boolean surfaceAlive = false;
    private volatile long activeRenderUntilMs = 0L;
    private Thread renderThread;
    private float screenDensity = 2.5f;
    private Handler uiHandler;
    private boolean lastTextInputActive = false;
    private boolean softKeyboardVisible = false;
    private static final long LONG_PRESS_MS    = 420L;
    private static final long MULTI_TAP_MAX_MS = 450L;

    private boolean gestureActive = false;
    private int touchMaxPtrs = 0;
    private boolean singleMoved = false;
    private boolean twoFingerMoved = false;
    private boolean longPressFired = false;
    private long touchDownMs = 0L;
    private float lastTouchX = 0.0f;
    private float lastTouchY = 0.0f;
    private float twoMidX = 0.0f;
    private float twoMidY = 0.0f;
    private float twoLastX = 0.0f;
    private float twoLastY = 0.0f;
    private final float[] touchAnchorX = new float[2];
    private final float[] touchAnchorY = new float[2];
    private final boolean[] touchAnchorValid = new boolean[2];
    private Runnable longPressRunnable = null;
    private boolean mouseLeftDown = false;
    private boolean mouseLeftMoved = false;
    private float mouseDownX = 0.0f;
    private float mouseDownY = 0.0f;
    private boolean mouseRightDown = false;

    private void cancelLongPressTimers() {
        if (uiHandler != null && longPressRunnable != null) {
            uiHandler.removeCallbacks(longPressRunnable);
            longPressRunnable = null;
        }
    }

    private final class LauncherSurfaceView extends SurfaceView {
        LauncherSurfaceView(Context ctx) {
            super(ctx);
            setFocusable(true);
            setFocusableInTouchMode(true);
        }

        @Override
        public boolean onCheckIsTextEditor() {
            return true;
        }

        @Override
        public InputConnection onCreateInputConnection(EditorInfo outAttrs) {
            outAttrs.inputType = InputType.TYPE_CLASS_TEXT
                    | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                    | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD;
            outAttrs.imeOptions = EditorInfo.IME_FLAG_NO_FULLSCREEN
                    | EditorInfo.IME_FLAG_NO_EXTRACT_UI
                    | EditorInfo.IME_ACTION_DONE;
            return new BaseInputConnection(this, false) {
                @Override
                public boolean commitText(CharSequence text, int newCursorPosition) {
                    if (text != null) {
                        activeRenderUntilMs = System.currentTimeMillis() + 600L;
                        StringBuilder sb = new StringBuilder();
                        for (int i = 0; i < text.length(); i++) {
                            char c = text.charAt(i);
                            if (c == '\n') {
                                if (sb.length() > 0) {
                                    LauncherNative.nativeOnTextInput(sb.toString());
                                    sb.setLength(0);
                                }
                                LauncherNative.nativeOnKey(13, false);
                            } else if (c >= 0x20 && c <= 0x7E) {
                                sb.append(c);
                            }
                        }
                        if (sb.length() > 0) {
                            LauncherNative.nativeOnTextInput(sb.toString());
                        }
                    }
                    return true;
                }

                @Override
                public boolean setComposingText(CharSequence text, int newCursorPosition) {
                    return commitText(text, newCursorPosition);
                }

                @Override
                public boolean deleteSurroundingText(int beforeLength, int afterLength) {
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                    int count = Math.min(Math.max(beforeLength, 1), 16);
                    for (int i = 0; i < count; i++) {
                        LauncherNative.nativeOnKey(8, false);
                    }
                    return true;
                }

                @Override
                public boolean sendKeyEvent(KeyEvent event) {
                    if (event != null) {
                        return ZuLauncherActivity.this.dispatchKeyEvent(event);
                    }
                    return super.sendKeyEvent(event);
                }

                @Override
                public boolean performEditorAction(int actionCode) {
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                    LauncherNative.nativeOnKey(13, false);
                    hideSoftKeyboard();
                    return true;
                }
            };
        }
    }

    private void showSoftKeyboard() {
        if (surfaceView == null) return;
        surfaceView.requestFocus();
        surfaceView.post(new Runnable() {
            @Override
            public void run() {
                if (isFinishing() || isDestroyed() || surfaceView == null) return;
                try {
                    surfaceView.requestFocus();
                    InputMethodManager imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
                    if (imm != null) {
                        boolean ok = imm.showSoftInput(surfaceView, InputMethodManager.SHOW_IMPLICIT);
                        if (!ok) {
                            imm.showSoftInput(surfaceView, InputMethodManager.SHOW_FORCED);
                        }
                        softKeyboardVisible = true;
                    }
                } catch (Throwable ignored) {
                }
            }
        });
    }

    private void hideSoftKeyboard() {
        softKeyboardVisible = false;
        if (surfaceView == null) return;
        try {
            InputMethodManager imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
            if (imm != null) {
                imm.hideSoftInputFromWindow(surfaceView.getWindowToken(), 0);
            }
        } catch (Throwable ignored) {
        }
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_DEL) {
            activeRenderUntilMs = System.currentTimeMillis() + 600L;
            LauncherNative.nativeOnKey(8, false);
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_ENTER || keyCode == KeyEvent.KEYCODE_NUMPAD_ENTER) {
            if (event == null || event.getRepeatCount() == 0) {
                activeRenderUntilMs = System.currentTimeMillis() + 600L;
                LauncherNative.nativeOnKey(13, false);
            }
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_ESCAPE) {
            if (event == null || event.getRepeatCount() == 0) {
                activeRenderUntilMs = System.currentTimeMillis() + 600L;
                LauncherNative.nativeOnKey(27, false);
            }
            return true;
        }
        if (event != null && event.isCtrlPressed() && keyCode == KeyEvent.KEYCODE_V) {
            if (event.getRepeatCount() == 0) {
                activeRenderUntilMs = System.currentTimeMillis() + 600L;
                LauncherNative.nativeOnKey('V', true);
            }
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_DPAD_UP || keyCode == KeyEvent.KEYCODE_DPAD_DOWN
                || keyCode == KeyEvent.KEYCODE_PAGE_UP || keyCode == KeyEvent.KEYCODE_PAGE_DOWN) {
            float step = (keyCode == KeyEvent.KEYCODE_DPAD_UP) ? 1.5f
                       : (keyCode == KeyEvent.KEYCODE_DPAD_DOWN) ? -1.5f
                       : (keyCode == KeyEvent.KEYCODE_PAGE_UP) ? 6.0f : -6.0f;
            float cx = surfaceView != null ? surfaceView.getWidth() * 0.5f : 0.0f;
            float cy = surfaceView != null ? surfaceView.getHeight() * 0.5f : 0.0f;
            activeRenderUntilMs = System.currentTimeMillis() + 600L;
            LauncherNative.nativeOnScroll(cx, cy, 0.0f, step);
            return true;
        }
        if (event != null && !event.isCtrlPressed() && !event.isAltPressed()
                && LauncherNative.nativeIsTextInputActive()) {
            int uc = event.getUnicodeChar();
            if (uc >= 0x20 && uc <= 0x7E) {
                activeRenderUntilMs = System.currentTimeMillis() + 600L;
                LauncherNative.nativeOnTextInput(String.valueOf((char) uc));
                return true;
            }
        }
        return super.onKeyDown(keyCode, event);
    }

    private final Runnable actionPoller = new Runnable() {
        @Override
        public void run() {
            String cmd = LauncherNative.nativePollJavaAction();
            while (cmd != null && !cmd.isEmpty()) {
                handleJavaAction(cmd);
                cmd = LauncherNative.nativePollJavaAction();
            }
            boolean textActive = LauncherNative.nativeIsTextInputActive();
            if (textActive && !lastTextInputActive) {
                showSoftKeyboard();
            } else if (!textActive && (lastTextInputActive || softKeyboardVisible)) {
                hideSoftKeyboard();
            }
            lastTextInputActive = textActive;
            if (!isFinishing() && !isDestroyed()) {
                uiHandler.postDelayed(this, LauncherNative.nativeIsBusy() ? 50L : 120L);
            }
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        uiHandler = new Handler(Looper.getMainLooper());
        screenDensity = getResources().getDisplayMetrics().density;

        SharedPreferences prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        String initDir = prefs.getString(KEY_LAST_DIR, "");
        if (initDir == null || initDir.isEmpty()) {
            initDir = discoverDefaultZumaDir();
        }

        LauncherNative.nativeInit(this, initDir, getFilesDir().getAbsolutePath(), hasStoragePerm());
        syncSystemTheme();
        bakeAndUploadFontAtlas();
        uploadAppIcon();

        final FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xFF16181C);
        surfaceView = new LauncherSurfaceView(this);
        surfaceView.getHolder().addCallback(this);
        final float singleSlop = Math.max(12.0f, 14.0f * screenDensity);
        final float multiSlop  = Math.max(20.0f, 24.0f * screenDensity);
        surfaceView.setOnTouchListener(new View.OnTouchListener() {
            @Override
            public boolean onTouch(View v, MotionEvent event) {
                activeRenderUntilMs = System.currentTimeMillis() + 600L;
                int act = event.getActionMasked();
                boolean isMouse = event.isFromSource(InputDevice.SOURCE_MOUSE)
                        || event.isFromSource(InputDevice.SOURCE_MOUSE_RELATIVE);
                if (isMouse) {
                    int bs = event.getButtonState();
                    if (act == MotionEvent.ACTION_DOWN) {
                        if ((bs & MotionEvent.BUTTON_SECONDARY) != 0) {
                            mouseRightDown = true;
                            LauncherNative.nativeOnRightClick(event.getX(), event.getY());
                            return true;
                        }
                        mouseLeftDown = true;
                        mouseLeftMoved = false;
                        mouseDownX = event.getX();
                        mouseDownY = event.getY();
                        LauncherNative.nativeOnTouch(0, mouseDownX, mouseDownY);
                        return true;
                    }
                    if (mouseRightDown) {
                        if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                            mouseRightDown = false;
                        }
                        return true;
                    }
                    if (mouseLeftDown) {
                        float mx = event.getX();
                        float my = event.getY();
                        if (act == MotionEvent.ACTION_MOVE) {
                            float dx = mx - mouseDownX;
                            float dy = my - mouseDownY;
                            if (dx * dx + dy * dy > 36.0f) mouseLeftMoved = true;
                            LauncherNative.nativeOnTouch(2, mx, my);
                            return true;
                        }
                        if (act == MotionEvent.ACTION_UP) {
                            if (!mouseLeftMoved) {
                                LauncherNative.nativeOnTouch(5, mx, my);
                            } else {
                                LauncherNative.nativeOnTouch(1, mx, my);
                            }
                            mouseLeftDown = false;
                            mouseLeftMoved = false;
                            return true;
                        }
                        if (act == MotionEvent.ACTION_CANCEL) {
                            LauncherNative.nativeOnTouch(3, mx, my);
                            mouseLeftDown = false;
                            mouseLeftMoved = false;
                            return true;
                        }
                    }
                    return true;
                }
                long now = SystemClock.uptimeMillis();
                switch (act) {
                    case MotionEvent.ACTION_DOWN: {
                        cancelLongPressTimers();
                        final float rx = event.getX(0);
                        final float ry = event.getY(0);
                        lastTouchX = rx;
                        lastTouchY = ry;
                        gestureActive = true;
                        touchMaxPtrs = 1;
                        singleMoved = false;
                        twoFingerMoved = false;
                        longPressFired = false;
                        touchDownMs = now;
                        touchAnchorX[0] = rx;
                        touchAnchorY[0] = ry;
                        touchAnchorValid[0] = true;
                        touchAnchorValid[1] = false;
                        LauncherNative.nativeOnTouch(0, rx, ry);
                        if (lastTextInputActive) showSoftKeyboard();
                        if (uiHandler != null) {
                            longPressRunnable = new Runnable() {
                                @Override
                                public void run() {
                                    longPressRunnable = null;
                                    if (gestureActive && touchMaxPtrs == 1 && !singleMoved && !longPressFired) {
                                        longPressFired = true;
                                        LauncherNative.nativeOnTouch(3, lastTouchX, lastTouchY);
                                        surfaceView.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
                                        LauncherNative.nativeOnRightClick(lastTouchX, lastTouchY);
                                    }
                                }
                            };
                            uiHandler.postDelayed(longPressRunnable, LONG_PRESS_MS);
                        }
                        return true;
                    }
                    case MotionEvent.ACTION_POINTER_DOWN: {
                        cancelLongPressTimers();
                        int pcount = event.getPointerCount();
                        if (touchMaxPtrs == 1 && pcount >= 2 && !longPressFired) {
                            LauncherNative.nativeOnTouch(3, lastTouchX, lastTouchY);
                        }
                        if (pcount > touchMaxPtrs) touchMaxPtrs = pcount;
                        if (pcount >= 2) {
                            for (int i = 0; i < 2; i++) {
                                int pid = event.getPointerId(i);
                                if (pid >= 0 && pid < 2) {
                                    touchAnchorX[pid] = event.getX(i);
                                    touchAnchorY[pid] = event.getY(i);
                                    touchAnchorValid[pid] = true;
                                }
                            }
                            twoMidX = (event.getX(0) + event.getX(1)) * 0.5f;
                            twoMidY = (event.getY(0) + event.getY(1)) * 0.5f;
                            twoLastX = twoMidX;
                            twoLastY = twoMidY;
                        }
                        return true;
                    }
                    case MotionEvent.ACTION_MOVE: {
                        if (!gestureActive) return true;
                        int pcount = event.getPointerCount();
                        if (pcount > touchMaxPtrs) touchMaxPtrs = pcount;
                        if (touchMaxPtrs >= 2) {
                            if (pcount >= 2) {
                                float mx = (event.getX(0) + event.getX(1)) * 0.5f;
                                float my = (event.getY(0) + event.getY(1)) * 0.5f;
                                for (int i = 0; i < 2; i++) {
                                    int pid = event.getPointerId(i);
                                    if (pid >= 0 && pid < 2 && touchAnchorValid[pid]) {
                                        float dx = event.getX(i) - touchAnchorX[pid];
                                        float dy = event.getY(i) - touchAnchorY[pid];
                                        if (dx * dx + dy * dy > multiSlop * multiSlop) {
                                            twoFingerMoved = true;
                                        }
                                    }
                                }
                                float dxScroll = -(mx - twoLastX) * 0.04f;
                                float dyScroll = (my - twoLastY) * 0.05f;
                                twoLastX = mx;
                                twoLastY = my;
                                if (twoFingerMoved && (dxScroll != 0.0f || dyScroll != 0.0f)) {
                                    LauncherNative.nativeOnScroll(mx, my, dxScroll, dyScroll);
                                }
                            }
                            return true;
                        }
                        float rx = event.getX(0);
                        float ry = event.getY(0);
                        lastTouchX = rx;
                        lastTouchY = ry;
                        if (touchAnchorValid[0]) {
                            float dx = rx - touchAnchorX[0];
                            float dy = ry - touchAnchorY[0];
                            if (dx * dx + dy * dy > singleSlop * singleSlop) {
                                singleMoved = true;
                                cancelLongPressTimers();
                            }
                        }
                        if (!longPressFired) {
                            LauncherNative.nativeOnTouch(2, rx, ry);
                        }
                        return true;
                    }
                    case MotionEvent.ACTION_POINTER_UP:
                        cancelLongPressTimers();
                        return true;
                    case MotionEvent.ACTION_UP: {
                        cancelLongPressTimers();
                        if (!gestureActive) return true;
                        if (!longPressFired) {
                            if (touchMaxPtrs == 2 && !twoFingerMoved && (now - touchDownMs <= MULTI_TAP_MAX_MS)) {
                                surfaceView.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
                                LauncherNative.nativeOnRightClick(twoMidX, twoMidY);
                            } else if (touchMaxPtrs == 1) {
                                float ux = event.getX(0);
                                float uy = event.getY(0);
                                if (!singleMoved) {
                                    LauncherNative.nativeOnTouch(5, ux, uy);
                                } else {
                                    LauncherNative.nativeOnTouch(1, ux, uy);
                                }
                            }
                        }
                        gestureActive = false;
                        touchMaxPtrs = 0;
                        singleMoved = false;
                        twoFingerMoved = false;
                        longPressFired = false;
                        touchAnchorValid[0] = false;
                        touchAnchorValid[1] = false;
                        return true;
                    }
                    case MotionEvent.ACTION_CANCEL: {
                        cancelLongPressTimers();
                        if (gestureActive && touchMaxPtrs == 1 && !longPressFired) {
                            LauncherNative.nativeOnTouch(3, lastTouchX, lastTouchY);
                        }
                        gestureActive = false;
                        touchMaxPtrs = 0;
                        singleMoved = false;
                        twoFingerMoved = false;
                        longPressFired = false;
                        touchAnchorValid[0] = false;
                        touchAnchorValid[1] = false;
                        return true;
                    }
                    default:
                        return true;
                }
            }
        });
        surfaceView.setOnGenericMotionListener(new View.OnGenericMotionListener() {
            @Override
            public boolean onGenericMotion(View v, MotionEvent event) {
                int act = event.getActionMasked();
                if (act == MotionEvent.ACTION_SCROLL) {
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                    LauncherNative.nativeOnScroll(
                            event.getX(), event.getY(),
                            event.getAxisValue(MotionEvent.AXIS_HSCROLL),
                            event.getAxisValue(MotionEvent.AXIS_VSCROLL));
                    return true;
                }
                if (act == MotionEvent.ACTION_HOVER_MOVE) {
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                    LauncherNative.nativeOnTouch(4, event.getX(), event.getY());
                    return true;
                }
                return false;
            }
        });
        root.addView(surfaceView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));
        root.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
                if (Build.VERSION.SDK_INT >= 30) {
                    Insets sys = insets.getInsets(
                            WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                    v.setPadding(sys.left, sys.top, sys.right, sys.bottom);
                } else {
                    v.setPadding(
                            insets.getSystemWindowInsetLeft(),
                            insets.getSystemWindowInsetTop(),
                            insets.getSystemWindowInsetRight(),
                            insets.getSystemWindowInsetBottom());
                }
                return insets;
            }
        });
        setContentView(root);
        root.requestApplyInsets();
        uiHandler.postDelayed(actionPoller, 100L);
    }

    @Override
    protected void onPause() {
        cancelLongPressTimers();
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        LauncherNative.nativeSetStoragePerm(hasStoragePerm());
        activeRenderUntilMs = System.currentTimeMillis() + 500L;
    }

    @Override
    protected void onDestroy() {
        cancelLongPressTimers();
        if (uiHandler != null) {
            uiHandler.removeCallbacks(actionPoller);
        }
        String gd = LauncherNative.nativeGetGameDir();
        if (gd != null && !gd.isEmpty()) {
            getSharedPreferences(PREFS_NAME, MODE_PRIVATE).edit().putString(KEY_LAST_DIR, gd).apply();
        }
        super.onDestroy();
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        syncSystemTheme();
        activeRenderUntilMs = System.currentTimeMillis() + 500L;
    }

    private void syncSystemTheme() {
        int night = getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK;
        LauncherNative.nativeSetTheme((night == Configuration.UI_MODE_NIGHT_NO) ? 1 : 0);
    }

    private void uploadAppIcon() {
        Bitmap bmp = null;
        try {
            bmp = BitmapFactory.decodeResource(getResources(), R.mipmap.ic_launcher);
            if (bmp == null) return;
            int w = bmp.getWidth();
            int h = bmp.getHeight();
            if (w <= 0 || h <= 0) return;
            int[] argb = new int[w * h];
            bmp.getPixels(argb, 0, w, 0, 0, w, h);
            byte[] rgba = new byte[w * h * 4];
            for (int i = 0; i < argb.length; ++i) {
                int c = argb[i];
                int o = i * 4;
                rgba[o]     = (byte)((c >> 16) & 0xFF);
                rgba[o + 1] = (byte)((c >> 8) & 0xFF);
                rgba[o + 2] = (byte)(c & 0xFF);
                rgba[o + 3] = (byte)((c >> 24) & 0xFF);
            }
            LauncherNative.nativeUploadAppIcon(w, h, rgba);
        } catch (Throwable ignored) {
        } finally {
            if (bmp != null) bmp.recycle();
        }
    }

    private boolean hasStoragePerm() {
        if (Build.VERSION.SDK_INT >= 30) {
            return Environment.isExternalStorageManager();
        }
        return checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED
            && checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    private String discoverDefaultZumaDir() {
        File sd = Environment.getExternalStorageDirectory();
        String[] cands = new String[] {
            sd.getAbsolutePath() + "/Zuma Deluxe",
            sd.getAbsolutePath() + "/Games/Zuma Deluxe",
            sd.getAbsolutePath() + "/Download/Zuma Deluxe",
            sd.getAbsolutePath()
        };
        for (String c : cands) {
            File d = new File(c);
            if (d.isDirectory() && (new File(d, "Zuma.exe").isFile() || new File(d, "main.pak").isFile())) {
                return c;
            }
        }
        return sd.getAbsolutePath() + "/Zuma Deluxe";
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        final Surface surf = holder.getSurface();
        surfaceAlive = true;
        activeRenderUntilMs = System.currentTimeMillis() + 800L;
        renderThread = new Thread(new Runnable() {
            @Override
            public void run() {
                LauncherNative.nativeSurfaceCreated(surf);
                long prev = System.nanoTime();
                try {
                    while (surfaceAlive) {
                        long now = System.nanoTime();
                        float dt = (now - prev) / 1_000_000_000.0f;
                        if (dt <= 0.0f || dt > 0.25f) dt = 0.016f;
                        prev = now;
                        boolean active = LauncherNative.nativeIsBusy()
                                || LauncherNative.nativeIsDirtyAndClear()
                                || System.currentTimeMillis() < activeRenderUntilMs;
                        LauncherNative.nativeRenderFrame(dt);
                        try {
                            Thread.sleep(active ? 16L : 120L);
                        } catch (InterruptedException ignored) {
                            break;
                        }
                    }
                } finally {
                    LauncherNative.nativeSurfaceDestroyed();
                }
            }
        }, "ZlClayRender");
        renderThread.start();
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        activeRenderUntilMs = System.currentTimeMillis() + 500L;
        LauncherNative.nativeSurfaceChanged(width, height, screenDensity);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        surfaceAlive = false;
        if (renderThread != null) {
            renderThread.interrupt();
            try { renderThread.join(1500); } catch (InterruptedException ignored) {}
            renderThread = null;
        }
    }

    private void bakeAndUploadFontAtlas() {
        final String[] assetPaths = {
            "fonts/AtkinsonHyperlegible-Regular.ttf",
            "fonts/AtkinsonHyperlegible-Bold.ttf",
            "fonts/JetBrainsMono-Regular.ttf",
            "fonts/JetBrainsMono-Bold.ttf",
            "fonts/AtkinsonHyperlegible-Bold.ttf"
        };
        final int FONT_COUNT = 5;
        final int FIRST_CH = 32;
        final int CHAR_CNT = 95;
        final int ATLAS_W = 1024;
        final int ATLAS_H = 1024;
        final float BASE_PX = 34.0f;

        float[] advances = new float[FONT_COUNT * CHAR_CNT];
        float[] u0 = new float[FONT_COUNT * CHAR_CNT];
        float[] v0 = new float[FONT_COUNT * CHAR_CNT];
        float[] u1 = new float[FONT_COUNT * CHAR_CNT];
        float[] v1 = new float[FONT_COUNT * CHAR_CNT];
        float[] gw = new float[FONT_COUNT * CHAR_CNT];
        float[] gh = new float[FONT_COUNT * CHAR_CNT];
        float[] ascents = new float[FONT_COUNT];
        float[] lineHs = new float[FONT_COUNT];

        Bitmap bmp = Bitmap.createBitmap(ATLAS_W, ATLAS_H, Bitmap.Config.ARGB_8888);
        bmp.eraseColor(Color.TRANSPARENT);
        Canvas canvas = new Canvas(bmp);
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        paint.setColor(Color.WHITE);
        paint.setTextSize(BASE_PX);

        int penX = 2, penY = 2, rowH = 0;
        for (int f = 0; f < FONT_COUNT; f++) {
            Typeface tf;
            try {
                tf = Typeface.createFromAsset(getAssets(), assetPaths[f]);
            } catch (Exception e) {
                tf = (f == 2 || f == 3) ? Typeface.MONOSPACE : Typeface.SANS_SERIF;
            }
            paint.setTypeface(tf);
            Paint.FontMetrics fm = paint.getFontMetrics();
            float asc = -fm.ascent;
            float lh = (fm.descent - fm.ascent) + 2.0f;
            ascents[f] = asc;
            lineHs[f] = lh;
            int cellH = (int) Math.ceil(lh) + 2;

            for (int c = 0; c < CHAR_CNT; c++) {
                String ch = String.valueOf((char) (FIRST_CH + c));
                float adv = paint.measureText(ch);
                int cellW = Math.max(4, (int) Math.ceil(adv) + 4);
                if (penX + cellW + 2 >= ATLAS_W) {
                    penX = 2;
                    penY += rowH + 2;
                    rowH = 0;
                }
                if (cellH > rowH) rowH = cellH;

                canvas.drawText(ch, penX + 1.0f, penY + asc, paint);
                int idx = f * CHAR_CNT + c;
                advances[idx] = adv;
                gw[idx] = adv + 2.0f;
                gh[idx] = lh;
                u0[idx] = (float) (penX + 1) / (float) ATLAS_W;
                v0[idx] = (float) penY / (float) ATLAS_H;
                u1[idx] = (float) (penX + 1 + adv + 2.0f) / (float) ATLAS_W;
                v1[idx] = (float) (penY + lh) / (float) ATLAS_H;
                penX += cellW + 2;
            }
        }

        int[] argb = new int[ATLAS_W * ATLAS_H];
        bmp.getPixels(argb, 0, ATLAS_W, 0, 0, ATLAS_W, ATLAS_H);
        bmp.recycle();

        byte[] alpha = new byte[ATLAS_W * ATLAS_H];
        for (int i = 0; i < argb.length; i++) {
            alpha[i] = (byte) ((argb[i] >>> 24) & 0xFF);
        }

        LauncherNative.nativeUploadFontAtlas(
                ATLAS_W, ATLAS_H, BASE_PX,
                advances, u0, v0, u1, v1, gw, gh, ascents, lineHs, alpha);
    }

    private void handleJavaAction(String cmd) {
        if ("GRANT_STORAGE".equals(cmd)) {
            requestStoragePerm();
        } else if ("PICK_ZUMA_DIR".equals(cmd)) {
            openSystemFolderPicker(REQ_OPEN_DOC_TREE, LauncherNative.nativeGetGameDir(), new PathCallback() {
                @Override public void onPicked(String p) {
                    LauncherNative.nativeSetGameDir(p);
                    getSharedPreferences(PREFS_NAME, MODE_PRIVATE).edit().putString(KEY_LAST_DIR, p).apply();
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                }
            });
        } else if ("PICK_MOD_DIR".equals(cmd) || "PICK_PATCH_DIR".equals(cmd)) {
            openSystemFolderPicker(REQ_OPEN_DOC_TREE_MOD,
                    Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS).getAbsolutePath(),
                    new PathCallback() {
                        @Override public void onPicked(String p) {
                            LauncherNative.nativeBeginModSource(p);
                            activeRenderUntilMs = System.currentTimeMillis() + 600L;
                        }
                    });
        } else if ("PICK_MOD_FILE".equals(cmd) || "PICK_MOD_ZIP".equals(cmd)) {
            openSystemFilePicker(REQ_OPEN_DOC_MOD_FILE,
                    new String[] { ".zip", ".rar", ".7z", ".tar", ".tar.gz", ".tgz", ".tar.xz", ".txz", ".tar.bz2", ".tbz2" },
                    new PathCallback() {
                        @Override public void onPicked(String p) {
                            LauncherNative.nativeBeginModSource(p);
                            activeRenderUntilMs = System.currentTimeMillis() + 600L;
                        }
                    });
        } else if ("PICK_MOD_UNIFIED".equals(cmd)) {
            final String[] choices = new String[] {
                "Select Archive File (.zip / .7z / .rar / .tar.gz)...",
                "Select Mod / Patch Folder..."
            };
            new AlertDialog.Builder(this)
                    .setTitle("Install Mod or Patch")
                    .setItems(choices, new DialogInterface.OnClickListener() {
                        @Override public void onClick(DialogInterface d, int which) {
                            if (which == 0) {
                                handleJavaAction("PICK_MOD_FILE");
                            } else {
                                handleJavaAction("PICK_MOD_DIR");
                            }
                        }
                    })
                    .setNeutralButton("In-App Browser", new DialogInterface.OnClickListener() {
                        @Override public void onClick(DialogInterface d, int w) {
                            showFsPicker(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS).getAbsolutePath(),
                                    true, true,
                                    new String[] { ".zip", ".rar", ".7z", ".tar", ".tar.gz", ".tgz", ".tar.xz", ".txz", ".tar.bz2", ".tbz2" },
                                    new PathCallback() {
                                        @Override public void onPicked(String p) {
                                            LauncherNative.nativeBeginModSource(p);
                                            activeRenderUntilMs = System.currentTimeMillis() + 600L;
                                        }
                                    });
                        }
                    })
                    .setNegativeButton("Cancel", null)
                    .show();
        } else if ("PICK_ZC_FILE".equals(cmd)) {
            openSystemFilePicker(REQ_OPEN_DOC_ZC_FILE,
                    new String[] { ".apk", ".zip", ".exe", ".appimage", ".ipa", ".tar.gz", ".tgz" },
                    new PathCallback() {
                        @Override public void onPicked(String p) {
                            LauncherNative.nativeSetZcLocalPkg(p);
                            activeRenderUntilMs = System.currentTimeMillis() + 600L;
                        }
                    });
        } else if ("PICK_ZULUXER_FILE".equals(cmd)) {
            openSystemFilePicker(REQ_OPEN_DOC_ZLX_FILE,
                    new String[] { ".apk", ".zip", ".exe", ".appimage", ".ipa", ".tar.gz", ".tgz" },
                    new PathCallback() {
                        @Override public void onPicked(String p) {
                            LauncherNative.nativeSetZuluxerLocalPkg(p);
                            activeRenderUntilMs = System.currentTimeMillis() + 600L;
                        }
                    });
        } else if ("PICK_LUXOR_DIR".equals(cmd)) {
            openSystemFolderPicker(REQ_OPEN_DOC_TREE_LUXOR,
                    Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS).getAbsolutePath(),
                    new PathCallback() {
                        @Override public void onPicked(String p) {
                            LauncherNative.nativeSetLuxorPath(p);
                            activeRenderUntilMs = System.currentTimeMillis() + 600L;
                        }
                    });
        } else if ("PICK_LUXOR_MJZ".equals(cmd)) {
            openSystemFilePicker(REQ_OPEN_DOC_LUXOR_MJZ,
                    new String[] { ".mjz" },
                    new PathCallback() {
                        @Override public void onPicked(String p) {
                            LauncherNative.nativeSetLuxorPath(p);
                            activeRenderUntilMs = System.currentTimeMillis() + 600L;
                        }
                    });
        } else if (cmd.startsWith("LAUNCH_GAME|")) {
            String[] parts = cmd.split("\\|", -1);
            if (parts.length >= 5) {
                Intent it = new Intent(this, ZumaRunnerActivity.class);
                it.putExtra(ZumaRunnerActivity.EXTRA_GAME_DIR, parts[1]);
                it.putExtra(ZumaRunnerActivity.EXTRA_MOD_DIR, parts[2]);
                it.putExtra(ZumaRunnerActivity.EXTRA_PATCH_DIR, parts[3]);
                it.putExtra(ZumaRunnerActivity.EXTRA_USERDATA_DIR, parts[4]);
                boolean noZtl = (parts.length >= 6 && "1".equals(parts[5]));
                it.putExtra(ZumaRunnerActivity.EXTRA_NO_ZUMATEST_LOG, noZtl);
                startActivity(it);
            }
        } else if (cmd.startsWith("OPEN_URL|")) {
            String url = cmd.substring(9);
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
            } catch (Throwable t) {
                Toast.makeText(this, "Cannot open URL: " + url, Toast.LENGTH_SHORT).show();
            }
        } else if ("PASTE_TOKEN".equals(cmd)) {
            String clip = getClipboardText();
            if (clip != null && !clip.isEmpty()) {
                LauncherNative.nativePasteToken(clip);
                activeRenderUntilMs = System.currentTimeMillis() + 500L;
            } else {
                Toast.makeText(this, "Clipboard is empty", Toast.LENGTH_SHORT).show();
            }
        } else if (cmd.startsWith("PROMPT_TOKEN|")) {
            String pName = "1".equals(cmd.substring(13)) ? "GitLab" : "GitHub";
            final EditText et = new EditText(this);
            et.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
            et.setHint("Paste " + pName + " Personal Access Token");
            String clip = getClipboardText();
            if (clip != null && !clip.trim().isEmpty()) {
                et.setText(clip.trim());
            }
            new AlertDialog.Builder(this)
                    .setTitle("Enter " + pName + " Token")
                    .setView(et)
                    .setPositiveButton("OK", new DialogInterface.OnClickListener() {
                        @Override public void onClick(DialogInterface d, int w) {
                            LauncherNative.nativePasteToken(et.getText().toString().trim());
                            activeRenderUntilMs = System.currentTimeMillis() + 500L;
                        }
                    })
                    .setNegativeButton("Cancel", null)
                    .show();
        } else if (cmd.startsWith("COPY_TEXT|")) {
            String txt = cmd.substring(10);
            try {
                ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
                if (cm != null) {
                    cm.setPrimaryClip(ClipData.newPlainText("ZuLauncher Logs", txt));
                    Toast.makeText(this, "Copied logs to clipboard", Toast.LENGTH_SHORT).show();
                }
            } catch (Throwable ignored) {
            }
        } else if ("EXIT".equals(cmd)) {
            finish();
        }
    }

    private void requestStoragePerm() {
        if (Build.VERSION.SDK_INT >= 30) {
            try {
                Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName()));
                startActivityForResult(intent, REQ_ALL_FILES);
                return;
            } catch (Exception ignored) {
            }
            try {
                startActivityForResult(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION), REQ_ALL_FILES);
            } catch (Exception e) {
                Toast.makeText(this, "Grant All Files Access in Settings", Toast.LENGTH_LONG).show();
            }
        } else {
            requestPermissions(new String[] {
                Manifest.permission.READ_EXTERNAL_STORAGE,
                Manifest.permission.WRITE_EXTERNAL_STORAGE
            }, REQ_LEGACY_STORAGE);
        }
    }

    private interface PathCallback {
        void onPicked(String path);
    }

    private void showFsPicker(final String startPath, final boolean allowFolderSelect,
                              final boolean allowFiles, final String[] exts, final PathCallback cb) {
        if (!hasStoragePerm()) {
            requestStoragePerm();
            return;
        }
        File dir = new File((startPath != null && !startPath.isEmpty()) ? startPath : Environment.getExternalStorageDirectory().getAbsolutePath());
        if (!dir.isDirectory()) {
            dir = Environment.getExternalStorageDirectory();
        }
        final File cur = dir;
        File[] raw = cur.listFiles();
        List<File> items = new ArrayList<>();
        if (raw != null) {
            Arrays.sort(raw, new Comparator<File>() {
                @Override public int compare(File a, File b) {
                    if (a.isDirectory() != b.isDirectory()) return a.isDirectory() ? -1 : 1;
                    return a.getName().compareToIgnoreCase(b.getName());
                }
            });
            for (File f : raw) {
                if (f.getName().startsWith(".")) continue;
                if (f.isDirectory()) {
                    items.add(f);
                } else if (allowFiles) {
                    if (exts == null) {
                        items.add(f);
                    } else {
                        String low = f.getName().toLowerCase(Locale.US);
                        for (String e : exts) {
                            if (low.endsWith(e)) { items.add(f); break; }
                        }
                    }
                }
            }
        }

        final List<String> labels = new ArrayList<>();
        final List<File> targets = new ArrayList<>();
        if (cur.getParentFile() != null) {
            labels.add(".. (Parent Folder)");
            targets.add(cur.getParentFile());
        }
        for (File f : items) {
            labels.add((f.isDirectory() ? "[DIR] " : "") + f.getName());
            targets.add(f);
        }

        AlertDialog.Builder b = new AlertDialog.Builder(this);
        b.setTitle((allowFolderSelect && allowFiles ? "Select Archive or Folder: "
                : (allowFolderSelect ? "Select Folder: " : "Select File: ")) + cur.getAbsolutePath());
        b.setItems(labels.toArray(new String[0]), new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface dialog, int which) {
                File chosen = targets.get(which);
                if (chosen.isDirectory()) {
                    showFsPicker(chosen.getAbsolutePath(), allowFolderSelect, allowFiles, exts, cb);
                } else {
                    cb.onPicked(chosen.getAbsolutePath());
                }
            }
        });
        if (allowFolderSelect) {
            b.setPositiveButton("Use This Folder", new DialogInterface.OnClickListener() {
                @Override public void onClick(DialogInterface d, int w) {
                    cb.onPicked(cur.getAbsolutePath());
                }
            });
        }
        b.setNeutralButton("Type Path", new DialogInterface.OnClickListener() {
            @Override public void onClick(DialogInterface d, int w) {
                final EditText et = new EditText(ZuLauncherActivity.this);
                et.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
                et.setText(cur.getAbsolutePath());
                new AlertDialog.Builder(ZuLauncherActivity.this)
                        .setTitle("Enter Path")
                        .setView(et)
                        .setPositiveButton("OK", new DialogInterface.OnClickListener() {
                            @Override public void onClick(DialogInterface d2, int w2) {
                                cb.onPicked(et.getText().toString().trim());
                            }
                        })
                        .setNegativeButton("Cancel", null)
                        .show();
            }
        });
        b.setNegativeButton("Cancel", null);
        b.show();
    }

    private String getClipboardText() {
        try {
            ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm != null && cm.hasPrimaryClip()) {
                ClipData cd = cm.getPrimaryClip();
                if (cd != null && cd.getItemCount() > 0 && cd.getItemAt(0).getText() != null) {
                    return cd.getItemAt(0).getText().toString();
                }
            }
        } catch (Throwable ignored) {
        }
        return "";
    }

    private static void applyHeaderLine(HttpURLConnection conn, String line, String defaultKey) {
        if (conn == null || line == null || line.isEmpty()) return;
        int col = line.indexOf(':');
        if (col > 0) {
            String k = line.substring(0, col).trim();
            String v = line.substring(col + 1).trim();
            if (!k.isEmpty()) conn.setRequestProperty(k, v);
        } else if (defaultKey != null && !defaultKey.isEmpty()) {
            conn.setRequestProperty(defaultKey, line.trim());
        }
    }

    public static byte[] httpRequestBytes(String urlStr, String authHdr, String acceptHdr, int[] outCode) {
        if (outCode != null && outCode.length > 0) outCode[0] = 0;
        HttpURLConnection conn = null;
        try {
            String cur = urlStr;
            String origHost = new URL(cur).getHost();
            for (int hop = 0; hop < 8; hop++) {
                URL u = new URL(cur);
                conn = (HttpURLConnection) u.openConnection();
                conn.setInstanceFollowRedirects(false);
                conn.setConnectTimeout(20000);
                conn.setReadTimeout(30000);
                conn.setRequestProperty("User-Agent", "ZuLauncher/0.2.3");
                if (acceptHdr != null && !acceptHdr.isEmpty()) {
                    applyHeaderLine(conn, acceptHdr, "Accept");
                } else {
                    conn.setRequestProperty("Accept", "application/vnd.github+json");
                }
                if (authHdr != null && !authHdr.isEmpty() && u.getHost() != null && u.getHost().equalsIgnoreCase(origHost)) {
                    applyHeaderLine(conn, authHdr, "Authorization");
                }
                int code = conn.getResponseCode();
                if (outCode != null && outCode.length > 0) outCode[0] = code;
                if (code >= 300 && code < 400) {
                    String loc = conn.getHeaderField("Location");
                    conn.disconnect();
                    conn = null;
                    if (loc == null || loc.isEmpty()) return null;
                    cur = new URL(u, loc).toString();
                    continue;
                }
                if (code < 200 || code >= 300) return null;
                ByteArrayOutputStream baos = new ByteArrayOutputStream();
                byte[] buf = new byte[16384];
                try (InputStream is = conn.getInputStream()) {
                    int n;
                    while ((n = is.read(buf)) > 0) {
                        baos.write(buf, 0, n);
                    }
                }
                return baos.toByteArray();
            }
        } catch (Throwable ignored) {
        } finally {
            if (conn != null) conn.disconnect();
        }
        return null;
    }

    private void openSystemFolderPicker(int reqCode, String fallbackDir, PathCallback fallbackCb) {
        try {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            startActivityForResult(i, reqCode);
        } catch (Exception e) {
            showFsPicker(fallbackDir, true, false, null, fallbackCb);
        }
    }

    private void openSystemFilePicker(int reqCode, String[] fallbackExts, PathCallback fallbackCb) {
        try {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            startActivityForResult(i, reqCode);
        } catch (Exception e) {
            showFsPicker(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS).getAbsolutePath(),
                    false, true, fallbackExts, fallbackCb);
        }
    }

    private static String resolveTreeDocPath(String docId) {
        if (docId == null) return null;
        String path = null;
        if (docId.startsWith("primary:")) {
            path = "/storage/emulated/0/" + docId.substring("primary:".length());
        } else if ("primary".equals(docId)) {
            path = "/storage/emulated/0";
        } else if (docId.startsWith("home:")) {
            path = "/storage/emulated/0/Documents/" + docId.substring("home:".length());
        } else if ("home".equals(docId)) {
            path = "/storage/emulated/0/Documents";
        } else if (docId.startsWith("raw:")) {
            path = docId.substring("raw:".length());
        } else {
            int colon = docId.indexOf(':');
            if (colon > 0) {
                String vol = docId.substring(0, colon);
                String rel = docId.substring(colon + 1);
                File cand = new File("/storage/" + vol + "/" + rel);
                if (cand.exists()) path = cand.getAbsolutePath();
            }
        }
        while (path != null && path.length() > 1 && path.endsWith("/")) {
            path = path.substring(0, path.length() - 1);
        }
        return path;
    }

    private String queryDisplayName(Uri uri) {
        Cursor c = null;
        try {
            c = getContentResolver().query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null);
            if (c != null && c.moveToFirst()) {
                int idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0) {
                    String n = c.getString(idx);
                    if (n != null && !n.trim().isEmpty()) return n.trim();
                }
            }
        } catch (Throwable ignored) {
        } finally {
            if (c != null) c.close();
        }
        String last = uri.getLastPathSegment();
        if (last != null) {
            int sl = Math.max(last.lastIndexOf('/'), last.lastIndexOf(':'));
            if (sl >= 0 && sl + 1 < last.length()) last = last.substring(sl + 1);
            if (!last.trim().isEmpty()) return last.trim();
        }
        return "picked_file.bin";
    }

    private static String sanitizePickedFilename(String name) {
        String s = (name != null) ? name.trim() : "picked_file.bin";
        int sl = Math.max(s.lastIndexOf('/'), s.lastIndexOf('\\'));
        if (sl >= 0) s = s.substring(sl + 1);
        s = s.replaceAll("[^A-Za-z0-9._-]", "_");
        while (s.startsWith(".")) s = s.substring(1);
        return s.isEmpty() ? "picked_file.bin" : s;
    }

    private void resolvePickedFileAsync(final Uri uri, final PathCallback cb) {
        try {
            if (DocumentsContract.isDocumentUri(this, uri)) {
                String docId = DocumentsContract.getDocumentId(uri);
                String auth = uri.getAuthority();
                String direct = null;
                if ("com.android.externalstorage.documents".equals(auth)) {
                    direct = resolveTreeDocPath(docId);
                } else if (docId != null && docId.startsWith("raw:")) {
                    direct = docId.substring(4);
                }
                if (direct != null) {
                    File f = new File(direct);
                    if (f.isFile() && f.canRead()) {
                        cb.onPicked(f.getAbsolutePath());
                        return;
                    }
                }
            }
        } catch (Throwable ignored) {
        }

        final String safeName = sanitizePickedFilename(queryDisplayName(uri));
        Toast.makeText(this, "Loading " + safeName + "...", Toast.LENGTH_SHORT).show();
        new Thread(new Runnable() {
            @Override
            public void run() {
                File dir = new File(getCacheDir(), "picked");
                if (!dir.exists()) dir.mkdirs();
                File dst = new File(dir, safeName);
                File tmp = new File(dir, safeName + ".tmp");
                String err = null;
                try (InputStream is = getContentResolver().openInputStream(uri);
                     FileOutputStream fos = new FileOutputStream(tmp)) {
                    if (is == null) {
                        err = "Cannot open input stream for selected file";
                    } else {
                        byte[] buf = new byte[32768];
                        int n;
                        while ((n = is.read(buf)) > 0) {
                            fos.write(buf, 0, n);
                        }
                        fos.flush();
                    }
                } catch (Throwable t) {
                    err = t.getMessage();
                }
                if (err == null) {
                    if (dst.exists()) dst.delete();
                    if (!tmp.renameTo(dst)) {
                        err = "Failed to finalize cached file";
                    }
                } else {
                    try { tmp.delete(); } catch (Throwable ignored) {}
                }
                final String fErr = err;
                final String fPath = dst.getAbsolutePath();
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (fErr != null) {
                            Toast.makeText(ZuLauncherActivity.this, "File import failed: " + fErr, Toast.LENGTH_LONG).show();
                        } else {
                            cb.onPicked(fPath);
                        }
                        activeRenderUntilMs = System.currentTimeMillis() + 600L;
                    }
                });
            }
        }, "zl_saf_copy").start();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        try {
            int takeFlags = data.getFlags() & Intent.FLAG_GRANT_READ_URI_PERMISSION;
            if (takeFlags != 0) getContentResolver().takePersistableUriPermission(uri, takeFlags);
        } catch (Throwable ignored) {
        }

        if (requestCode == REQ_OPEN_DOC_TREE || requestCode == REQ_OPEN_DOC_TREE_MOD || requestCode == REQ_OPEN_DOC_TREE_LUXOR) {
            String docId = DocumentsContract.getTreeDocumentId(uri);
            String resolved = resolveTreeDocPath(docId);
            if (resolved != null) {
                if (requestCode == REQ_OPEN_DOC_TREE) {
                    LauncherNative.nativeSetGameDir(resolved);
                    getSharedPreferences(PREFS_NAME, MODE_PRIVATE).edit().putString(KEY_LAST_DIR, resolved).apply();
                } else if (requestCode == REQ_OPEN_DOC_TREE_MOD) {
                    LauncherNative.nativeBeginModSource(resolved);
                } else {
                    LauncherNative.nativeSetLuxorPath(resolved);
                }
                activeRenderUntilMs = System.currentTimeMillis() + 600L;
            } else {
                Toast.makeText(this, "Unsupported storage volume (" + docId + "). Use internal storage.", Toast.LENGTH_LONG).show();
            }
        } else if (requestCode == REQ_OPEN_DOC_MOD_FILE) {
            resolvePickedFileAsync(uri, new PathCallback() {
                @Override public void onPicked(String p) {
                    LauncherNative.nativeBeginModSource(p);
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                }
            });
        } else if (requestCode == REQ_OPEN_DOC_ZC_FILE) {
            resolvePickedFileAsync(uri, new PathCallback() {
                @Override public void onPicked(String p) {
                    LauncherNative.nativeSetZcLocalPkg(p);
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                }
            });
        } else if (requestCode == REQ_OPEN_DOC_ZLX_FILE) {
            resolvePickedFileAsync(uri, new PathCallback() {
                @Override public void onPicked(String p) {
                    LauncherNative.nativeSetZuluxerLocalPkg(p);
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                }
            });
        } else if (requestCode == REQ_OPEN_DOC_LUXOR_MJZ) {
            resolvePickedFileAsync(uri, new PathCallback() {
                @Override public void onPicked(String p) {
                    LauncherNative.nativeSetLuxorPath(p);
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                }
            });
        }
    }

    public static boolean httpDownloadWithHeaders(String urlStr, String authHdr, String acceptHdr, String dstPath, int[] outCode) {
        if (outCode != null && outCode.length > 0) outCode[0] = 0;
        HttpURLConnection conn = null;
        try {
            String cur = urlStr;
            String origHost = new URL(cur).getHost();
            for (int hop = 0; hop < 8; hop++) {
                URL u = new URL(cur);
                conn = (HttpURLConnection) u.openConnection();
                conn.setInstanceFollowRedirects(false);
                conn.setConnectTimeout(20000);
                conn.setReadTimeout(120000);
                conn.setRequestProperty("User-Agent", "ZuLauncher/0.2.3");
                if (acceptHdr != null && !acceptHdr.isEmpty()) {
                    applyHeaderLine(conn, acceptHdr, "Accept");
                }
                if (authHdr != null && !authHdr.isEmpty() && u.getHost() != null && u.getHost().equalsIgnoreCase(origHost)) {
                    applyHeaderLine(conn, authHdr, "Authorization");
                }
                int code = conn.getResponseCode();
                if (outCode != null && outCode.length > 0) outCode[0] = code;
                if (code >= 300 && code < 400) {
                    String loc = conn.getHeaderField("Location");
                    conn.disconnect();
                    conn = null;
                    if (loc == null || loc.isEmpty()) return false;
                    cur = new URL(u, loc).toString();
                    continue;
                }
                if (code < 200 || code >= 300) return false;
                File out = new File(dstPath);
                if (out.getParentFile() != null) out.getParentFile().mkdirs();
                byte[] buf = new byte[32768];
                try (InputStream is = conn.getInputStream(); FileOutputStream fos = new FileOutputStream(out)) {
                    int n;
                    while ((n = is.read(buf)) > 0) {
                        fos.write(buf, 0, n);
                    }
                }
                return out.isFile() && out.length() > 0;
            }
        } catch (Throwable ignored) {
        } finally {
            if (conn != null) conn.disconnect();
        }
        return false;
    }

    public static byte[] httpGetBytes(String urlStr) {
        return httpRequestBytes(urlStr, null, null, null);
    }

    public static boolean httpDownloadToFile(String urlStr, String dstPath) {
        return httpDownloadWithHeaders(urlStr, null, null, dstPath, null);
    }
}
