package com.rizkybayuu.zulauncher;

import android.view.Surface;

public final class LauncherNative {
    static {
        System.loadLibrary("zulauncher");
    }

    public static native void nativeInit(ZuLauncherActivity activity, String initialDir, String confDir, boolean hasStoragePerm);
    public static native void nativeSetStoragePerm(boolean hasStoragePerm);
    public static native void nativeSetTheme(int theme);

    public static native void nativeUploadFontAtlas(
            int atlasW, int atlasH, float basePxSize,
            float[] advances, float[] u0, float[] v0, float[] u1, float[] v1,
            float[] gw, float[] gh, float[] ascents, float[] lineHs,
            byte[] alphaPixels);

    public static native void nativeUploadAppIcon(int w, int h, byte[] rgba);

    public static native void nativeSurfaceCreated(Surface surface);
    public static native void nativeSurfaceChanged(int width, int height, float density);
    public static native void nativeSurfaceDestroyed();
    public static native void nativeRenderFrame(float dtSec);

    public static native void nativeOnTouch(int action, float x, float y);
    public static native void nativeOnRightClick(float x, float y);
    public static native void nativeOnScroll(float x, float y, float dx, float dy);
    public static native void nativeOnTextInput(String text);
    public static native void nativeOnKey(int keyCode, boolean ctrlDown);
    public static native boolean nativeIsTextInputActive();

    public static native void nativeSetGameDir(String dirPath);
    public static native void nativeBeginModSource(String path);
    public static native void nativeSetZcLocalPkg(String path);
    public static native void nativeSetLuxorPath(String path);
    public static native void nativeSetZuluxerLocalPkg(String path);
    public static native void nativePasteToken(String token);

    public static native boolean nativeIsBusy();
    public static native boolean nativeIsDirtyAndClear();
    public static native String nativeGetGameDir();
    public static native String nativePollJavaAction();
}
