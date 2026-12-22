package com.insccoin.picomarket;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/** Backing up the save folder as a zip, and bringing files back in. */
final class SaveFiles {
    private static final long MAX = 64L << 20;      // far above any save; stops a zip bomb

    private SaveFiles() {}

    static int export(File root, OutputStream to) throws IOException {
        int n = 0;
        try (ZipOutputStream z = new ZipOutputStream(to)) {
            n += add(z, root, "");
            n += add(z, new File(root, "Challenges"), "Challenges/");
        }
        return n;
    }
    private static int add(ZipOutputStream z, File dir, String prefix) throws IOException {
        File[] files = dir.listFiles();
        int n = 0;
        if (files == null) return 0;
        for (File f : files) {
            if (!f.isFile() || f.getName().endsWith(".part")) continue;
            z.putNextEntry(new ZipEntry(prefix + f.getName()));
            try (InputStream in = new FileInputStream(f)) { copy(in, z); }
            z.closeEntry();
            n++;
        }
        return n;
    }

    /** One picked file: a backup zip, or a single save, scenario or challenge. */
    static int importFrom(File root, String name, InputStream in) throws IOException {
        if (!name.toLowerCase(java.util.Locale.ROOT).endsWith(".zip")) return put(root, name, in) ? 1 : 0;
        int n = 0;
        try (ZipInputStream z = new ZipInputStream(in)) {
            for (ZipEntry e; (e = z.getNextEntry()) != null; ) if (!e.isDirectory() && put(root, e.getName(), z)) n++;
        }
        return n;
    }

    /** Where a file of this name belongs, or null when it is not one of the game's.
     *  Only the last part of the name counts, so a zip cannot write elsewhere. */
    static File place(File root, String path) {
        String name = path.substring(Math.max(path.lastIndexOf('/'), path.lastIndexOf('\\')) + 1);
        if (name.matches("autosave\\.txt|save[1-8]\\.txt|settings\\.config|records\\.txt|journal_(trades|events|daily)\\.csv"))
            return new File(root, name);
        if (name.matches("[A-Za-z0-9_\\- ]{1,40}\\.(scn|chal)")) return new File(new File(root, "Challenges"), name);
        return null;
    }

    private static boolean put(File root, String path, InputStream in) throws IOException {
        File to = place(root, path);
        if (to == null) return false;
        File dir = to.getParentFile();
        if (dir != null && !dir.isDirectory() && !dir.mkdirs()) throw new IOException("no folder");
        File part = new File(to.getPath() + ".part");
        try (OutputStream out = new FileOutputStream(part)) { copy(in, out); }
        catch (IOException e) { part.delete(); throw e; }
        if (!part.renameTo(to)) { part.delete(); throw new IOException("could not replace " + to.getName()); }
        return true;
    }
    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] b = new byte[16384];
        long total = 0;
        for (int n; (n = in.read(b)) > 0; ) {
            total += n;
            if (total > MAX) throw new IOException("file too big");
            out.write(b, 0, n);
        }
    }
}
