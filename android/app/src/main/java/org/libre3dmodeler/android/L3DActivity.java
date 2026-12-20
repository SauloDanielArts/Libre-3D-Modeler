// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

package org.libre3dmodeler.android;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.res.AssetManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.system.Os;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.webkit.MimeTypeMap;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CountDownLatch;

// The program's activity: SDL runs the native program (libmain.so) in it.
// It prepares the data folder, and gives the native side the system file
// picker, the share sheet, the touch input and a bar of keys.
public class L3DActivity extends SDLActivity {
    private static final String TAG = "Libre3DModeler";
    private static final int REQUEST_OPEN = 1;
    private static final int REQUEST_SAVE = 2;

    private static L3DActivity sInstance;

    // the picker's answer, handed from the UI thread to the waiting native thread
    private static CountDownLatch sPickLatch;
    private static Uri sPickedUri;

    // a finger or stylus event: type 0 down, 1 move, 2 up, 3 cancel;
    // pen 0 finger, 1 stylus, 2 eraser end, 3 stylus with its side button
    public static native void nativeTouch(int type, int id, int pen, float x, float y, float pressure);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        sInstance = this;
        prepareFolders();
        // "Open with" from another app: SDL opens the file of the intent, so it gets a local copy
        Intent intent = getIntent();
        if (intent != null && Intent.ACTION_VIEW.equals(intent.getAction()) && intent.getData() != null) {
            String path = localFileOf(intent.getData());
            setIntent(path != null ? new Intent(Intent.ACTION_VIEW, Uri.fromFile(new File(path))) : new Intent(Intent.ACTION_MAIN));
        }
        super.onCreate(savedInstanceState);
        if (mLayout != null)
            KeyBar.attach(this, mLayout);
    }

    // "Open with" while the program runs: the file is opened as a dropped file
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (intent == null || !Intent.ACTION_VIEW.equals(intent.getAction()) || intent.getData() == null)
            return;
        final Uri uri = intent.getData();
        new Thread(() -> {
            String path = localFileOf(uri);
            if (path != null)
                SDLActivity.onNativeDropFile(path);
        }).start();
    }

    // a local file with the content of a document of another app (kept in step with it)
    private String localFileOf(Uri uri) {
        try {
            if ("file".equals(uri.getScheme()))
                return uri.getPath();
            return DocumentSync.localFileFor(this, uri, true);
        } catch (Exception e) {
            Log.e(TAG, "cannot open " + uri, e);
            return null;
        }
    }

    // Hide the system bars again after the file picker or another app was in front
    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus)
            hideSystemBars();
    }

    private void hideSystemBars() {
        Window window = getWindow();
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = window.getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            window.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (sInstance == this)
            sInstance = null;
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    // SDL's mouse and joystick listener (protected in SDLActivity)
    static android.view.View.OnGenericMotionListener sdlMotionListener() {
        return getMotionListener();
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new L3DSurface(context);
    }

    // The native program reads its folders from the environment
    private void prepareFolders() {
        File files = getFilesDir();
        File storage = getExternalFilesDir(null);
        if (storage == null)
            storage = new File(files, "documents");
        storage.mkdirs();
        try {
            copyDataIfNew(files);
            Os.setenv("L3D_DATA_DIR", files.getAbsolutePath(), true);
            Os.setenv("L3D_STORAGE_DIR", storage.getAbsolutePath(), true);
            Os.setenv("HOME", files.getAbsolutePath(), true);
            Os.setenv("TMPDIR", getCacheDir().getAbsolutePath(), true);
            Os.setenv("L3D_DENSITY", Float.toString(getResources().getDisplayMetrics().density), true);
        } catch (Exception e) {
            Log.e(TAG, "cannot prepare the data folder", e);
        }
    }

    // data/ is in the APK: it is copied to the app's folder once for each installed version
    private void copyDataIfNew(File files) throws Exception {
        PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
        File stamp = new File(files, "data.version");
        String version = Long.toString(info.lastUpdateTime);
        if (stamp.exists() && version.equals(readText(stamp)))
            return;
        AssetManager assets = getAssets();
        List<String> list = new ArrayList<>();
        try (BufferedReader r = new BufferedReader(new InputStreamReader(assets.open("data/files.txt")))) {
            for (String line; (line = r.readLine()) != null; )
                if (!line.isEmpty())
                    list.add(line);
        }
        byte[] buf = new byte[65536];
        for (String name : list) {
            File out = new File(files, name);
            out.getParentFile().mkdirs();
            try (InputStream in = assets.open(name); OutputStream o = new FileOutputStream(out)) {
                for (int n; (n = in.read(buf)) > 0; )
                    o.write(buf, 0, n);
            }
        }
        try (OutputStream o = new FileOutputStream(stamp)) {
            o.write(version.getBytes("UTF-8"));
        }
    }

    private static String readText(File f) {
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new java.io.FileInputStream(f), "UTF-8"))) {
            String line = r.readLine();
            return line != null ? line : "";
        } catch (Exception e) {
            return "";
        }
    }

    // Called by the native program on its own thread (she/android). Shows the system
    // picker and waits for it. Returns a local file for the picked document, or null.
    public static String pickFile(boolean save, String title, String name, String[] extensions) {
        final L3DActivity a = sInstance;
        if (a == null)
            return null;
        final Intent intent = new Intent(save ? Intent.ACTION_CREATE_DOCUMENT : Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        if (save) {
            intent.setType(mimeOf(name));
            intent.putExtra(Intent.EXTRA_TITLE, name);
        } else {
            List<String> mimes = new ArrayList<>();
            boolean any = extensions.length == 0;
            for (String ext : extensions) {
                String m = MimeTypeMap.getSingleton().getMimeTypeFromExtension(ext.toLowerCase());
                if (m == null)
                    any = true;   // a type Android does not know (.ase, .glb...): show every file
                else if (!mimes.contains(m))
                    mimes.add(m);
            }
            intent.setType("*/*");
            if (!any && !mimes.isEmpty())
                intent.putExtra(Intent.EXTRA_MIME_TYPES, mimes.toArray(new String[0]));
        }
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);

        sPickLatch = new CountDownLatch(1);
        sPickedUri = null;
        a.runOnUiThread(() -> {
            try {
                a.startActivityForResult(intent, save ? REQUEST_SAVE : REQUEST_OPEN);
            } catch (ActivityNotFoundException e) {
                Log.e(TAG, "no file picker", e);
                sPickLatch.countDown();
            }
        });
        try {
            sPickLatch.await();
        } catch (InterruptedException e) {
            return null;
        }
        Uri uri = sPickedUri;
        if (uri == null)
            return null;
        try {
            return DocumentSync.localFileFor(a, uri, !save);
        } catch (Exception e) {
            Log.e(TAG, "cannot use " + uri, e);
            return null;
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == REQUEST_OPEN || requestCode == REQUEST_SAVE) {
            Uri uri = resultCode == Activity.RESULT_OK && data != null ? data.getData() : null;
            if (uri != null) {
                int flags = Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
                try {
                    getContentResolver().takePersistableUriPermission(uri, flags);
                } catch (Exception e) {
                    // read only, or a provider without lasting permissions: fine for this session
                }
            }
            sPickedUri = uri;
            if (sPickLatch != null)
                sPickLatch.countDown();
            return;
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    // Called by the native program: the system share sheet for a file
    public static void shareFile(String path) {
        final L3DActivity a = sInstance;
        if (a == null)
            return;
        final File file = new File(path);
        a.runOnUiThread(() -> {
            Uri uri = L3DFileProvider.uriFor(a, file);
            if (uri == null) {
                Log.e(TAG, "cannot share " + file);
                return;
            }
            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType(mimeOf(file.getName()));
            send.putExtra(Intent.EXTRA_STREAM, uri);
            // the ClipData lets the share sheet also read the file (name and preview)
            send.setClipData(ClipData.newRawUri(file.getName(), uri));
            send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            a.startActivity(Intent.createChooser(send, file.getName()));
        });
    }

    static String mimeOf(String name) {
        int dot = name.lastIndexOf('.');
        String m = dot >= 0 ? MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substring(dot + 1).toLowerCase()) : null;
        return m != null ? m : "application/octet-stream";
    }
}
