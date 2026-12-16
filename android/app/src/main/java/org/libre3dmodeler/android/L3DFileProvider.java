// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

package org.libre3dmodeler.android;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;

// Gives other apps (the share sheet) read access to one of the program's files.
// Only files in the app's own folders are served.
public class L3DFileProvider extends ContentProvider {

    static String authority(Context ctx) {
        return ctx.getPackageName() + ".files";
    }

    static Uri uriFor(Context ctx, File file) {
        if (!allowed(ctx, file))
            return null;
        return new Uri.Builder().scheme("content").authority(authority(ctx))
            .encodedPath(Uri.encode(file.getAbsolutePath(), "/")).build();
    }

    private static boolean allowed(Context ctx, File file) {
        try {
            String path = file.getCanonicalPath();
            File[] roots = { ctx.getFilesDir(), ctx.getCacheDir(), ctx.getExternalFilesDir(null) };
            for (File root : roots)
                if (root != null && path.startsWith(root.getCanonicalPath() + File.separator))
                    return true;
        } catch (IOException e) {
            return false;
        }
        return false;
    }

    private File fileOf(Uri uri) throws FileNotFoundException {
        File f = new File(uri.getPath());
        if (!allowed(getContext(), f) || !f.isFile())
            throw new FileNotFoundException(uri.toString());
        return f;
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        return ParcelFileDescriptor.open(fileOf(uri), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] args, String sort) {
        File f;
        try {
            f = fileOf(uri);
        } catch (FileNotFoundException e) {
            return null;
        }
        if (projection == null)
            projection = new String[] { OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE };
        MatrixCursor c = new MatrixCursor(projection, 1);
        Object[] row = new Object[projection.length];
        for (int i = 0; i < projection.length; i++) {
            if (OpenableColumns.DISPLAY_NAME.equals(projection[i]))
                row[i] = f.getName();
            else if (OpenableColumns.SIZE.equals(projection[i]))
                row[i] = f.length();
        }
        c.addRow(row);
        return c;
    }

    @Override
    public String getType(Uri uri) {
        return L3DActivity.mimeOf(uri.getLastPathSegment() != null ? uri.getLastPathSegment() : "");
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException();
    }

    @Override
    public int delete(Uri uri, String selection, String[] args) {
        throw new UnsupportedOperationException();
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] args) {
        throw new UnsupportedOperationException();
    }
}
