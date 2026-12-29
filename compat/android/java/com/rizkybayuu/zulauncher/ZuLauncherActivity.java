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
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.text.InputType;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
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
    private static final int REQ_OPEN_DOC_TREE     = 1103;
    private static final int REQ_OPEN_DOC_TREE_MOD = 1104;
    private static final String PREFS_NAME      = "zulauncher_prefs";
    private static final String KEY_LAST_DIR    = "last_game_dir";

    private SurfaceView surfaceView;
    private volatile boolean surfaceAlive = false;
    private volatile long activeRenderUntilMs = 0L;
    private Thread renderThread;
    private float screenDensity = 2.5f;
    private Handler uiHandler;

    private final Runnable actionPoller = new Runnable() {
        @Override
        public void run() {
            String cmd = LauncherNative.nativePollJavaAction();
            while (cmd != null && !cmd.isEmpty()) {
                handleJavaAction(cmd);
                cmd = LauncherNative.nativePollJavaAction();
            }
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
        surfaceView = new SurfaceView(this);
        surfaceView.getHolder().addCallback(this);
        surfaceView.setOnTouchListener(new View.OnTouchListener() {
            @Override
            public boolean onTouch(View v, MotionEvent event) {
                activeRenderUntilMs = System.currentTimeMillis() + 600L;
                int act = event.getActionMasked();
                int nativeAct;
                switch (act) {
                    case MotionEvent.ACTION_DOWN:   nativeAct = 0; break;
                    case MotionEvent.ACTION_UP:     nativeAct = 1; break;
                    case MotionEvent.ACTION_MOVE:   nativeAct = 2; break;
                    case MotionEvent.ACTION_CANCEL: nativeAct = 3; break;
                    default: return true;
                }
                LauncherNative.nativeOnTouch(nativeAct, event.getX(), event.getY());
                return true;
            }
        });
        surfaceView.setOnGenericMotionListener(new View.OnGenericMotionListener() {
            @Override
            public boolean onGenericMotion(View v, MotionEvent event) {
                if (event.getAction() == MotionEvent.ACTION_SCROLL) {
                    activeRenderUntilMs = System.currentTimeMillis() + 600L;
                    LauncherNative.nativeOnScroll(
                            event.getX(), event.getY(),
                            event.getAxisValue(MotionEvent.AXIS_HSCROLL),
                            event.getAxisValue(MotionEvent.AXIS_VSCROLL));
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
    protected void onResume() {
        super.onResume();
        LauncherNative.nativeSetStoragePerm(hasStoragePerm());
        activeRenderUntilMs = System.currentTimeMillis() + 500L;
    }

    @Override
    protected void onDestroy() {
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
            try {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                startActivityForResult(i, REQ_OPEN_DOC_TREE);
            } catch (Exception e) {
                showFsPicker(LauncherNative.nativeGetGameDir(), true, false, null, new PathCallback() {
                    @Override public void onPicked(String p) {
                        LauncherNative.nativeSetGameDir(p);
                        getSharedPreferences(PREFS_NAME, MODE_PRIVATE).edit().putString(KEY_LAST_DIR, p).apply();
                        activeRenderUntilMs = System.currentTimeMillis() + 500L;
                    }
                });
            }
        } else if ("PICK_MOD_DIR".equals(cmd) || "PICK_PATCH_DIR".equals(cmd)) {
            try {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                startActivityForResult(i, REQ_OPEN_DOC_TREE_MOD);
            } catch (Exception e) {
                showFsPicker(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS).getAbsolutePath(),
                        true, false, null, new PathCallback() {
                            @Override public void onPicked(String p) {
                                LauncherNative.nativeBeginModSource(p);
                                activeRenderUntilMs = System.currentTimeMillis() + 500L;
                            }
                        });
            }
        } else if ("PICK_MOD_UNIFIED".equals(cmd) || "PICK_MOD_ZIP".equals(cmd)) {
            showFsPicker(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS).getAbsolutePath(),
                    true, true,
                    new String[] { ".zip", ".rar", ".7z", ".tar", ".tar.gz", ".tgz", ".tar.xz", ".txz", ".tar.bz2", ".tbz2" },
                    new PathCallback() {
                        @Override public void onPicked(String p) {
                            LauncherNative.nativeBeginModSource(p);
                            activeRenderUntilMs = System.currentTimeMillis() + 500L;
                        }
                    });
        } else if ("PICK_ZC_FILE".equals(cmd)) {
            showFsPicker(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS).getAbsolutePath(),
                    false, true, new String[] { ".zip", ".exe", ".apk" }, new PathCallback() {
                        @Override public void onPicked(String p) {
                            LauncherNative.nativeSetZcLocalPkg(p);
                            activeRenderUntilMs = System.currentTimeMillis() + 500L;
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
                conn.setRequestProperty("User-Agent", "ZuLauncher/0.2.1");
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

    private static String resolveTreeDocPath(String docId) {
        if (docId == null) return null;
        if (docId.startsWith("primary:")) {
            return "/storage/emulated/0/" + docId.substring("primary:".length());
        }
        if ("primary".equals(docId)) {
            return "/storage/emulated/0";
        }
        int colon = docId.indexOf(':');
        if (colon > 0) {
            String vol = docId.substring(0, colon);
            String rel = docId.substring(colon + 1);
            File cand = new File("/storage/" + vol + "/" + rel);
            if (cand.exists()) return cand.getAbsolutePath();
        }
        return null;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if ((requestCode == REQ_OPEN_DOC_TREE || requestCode == REQ_OPEN_DOC_TREE_MOD)
                && resultCode == RESULT_OK && data != null) {
            Uri uri = data.getData();
            if (uri != null) {
                String docId = DocumentsContract.getTreeDocumentId(uri);
                String resolved = resolveTreeDocPath(docId);
                if (resolved != null) {
                    if (requestCode == REQ_OPEN_DOC_TREE) {
                        LauncherNative.nativeSetGameDir(resolved);
                        getSharedPreferences(PREFS_NAME, MODE_PRIVATE).edit().putString(KEY_LAST_DIR, resolved).apply();
                    } else {
                        LauncherNative.nativeBeginModSource(resolved);
                    }
                    activeRenderUntilMs = System.currentTimeMillis() + 500L;
                } else {
                    Toast.makeText(this, "Unsupported storage volume (" + docId + "). Use internal storage.", Toast.LENGTH_LONG).show();
                }
            }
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
                conn.setRequestProperty("User-Agent", "ZuLauncher/0.2.1");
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
