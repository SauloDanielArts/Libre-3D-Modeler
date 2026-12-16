// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

package org.libre3dmodeler.android;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.FileObserver;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;

// The native program reads and writes plain files. A document picked in the
// system picker becomes a local copy in the cache; each time the program
// writes the copy, it goes back to the document.
final class DocumentSync {
    private static final String TAG = "Libre3DModeler";

    // keeps the watchers alive
    private static final List<FileObserver> sObservers = new ArrayList<>();
    private static int sNext = 0;

    private DocumentSync() { }

    // Returns the local file for uri. When read is true it gets the document's content.
    static synchronized String localFileFor(Context ctx, Uri uri, boolean read) throws Exception {
        ContentResolver cr = ctx.getContentResolver();
        String name = displayName(cr, uri);
        // a folder for each document: two picks with the same name do not mix
        File dir = new File(new File(ctx.getCacheDir(), "documents"), Integer.toString(++sNext) + "-" + System.currentTimeMillis());
        dir.mkdirs();
        File local = new File(dir, name);
        if (read) {
            try (InputStream in = cr.openInputStream(uri); OutputStream out = new FileOutputStream(local)) {
                copy(in, out);
            }
        }
        watch(ctx.getApplicationContext(), dir, name, uri);
        return local.getAbsolutePath();
    }

    private static String displayName(ContentResolver cr, Uri uri) {
        try (Cursor c = cr.query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) {
                String n = c.getString(0).replace('/', '_');
                if (!n.isEmpty())
                    return n;
            }
        } catch (Exception e) {
            // a provider without a name column
        }
        String last = uri.getLastPathSegment();
        return last != null ? last.replace('/', '_').replace(':', '_') : "document";
    }

    // Copies the local file to the document after each write (a write, or a file moved in its place)
    private static void watch(final Context ctx, final File dir, final String name, final Uri uri) {
        FileObserver o = new FileObserver(dir.getAbsolutePath(), FileObserver.CLOSE_WRITE | FileObserver.MOVED_TO) {
            @Override
            public void onEvent(int event, String path) {
                if (!name.equals(path))
                    return;
                File local = new File(dir, name);
                try (InputStream in = new FileInputStream(local);
                     OutputStream out = ctx.getContentResolver().openOutputStream(uri, "wt")) {
                    if (out != null)
                        copy(in, out);
                } catch (Exception e) {
                    Log.e(TAG, "cannot write " + uri, e);
                }
            }
        };
        o.startWatching();
        sObservers.add(o);
    }

    private static void copy(InputStream in, OutputStream out) throws Exception {
        byte[] buf = new byte[65536];
        for (int n; (n = in.read(buf)) > 0; )
            out.write(buf, 0, n);
    }
}
