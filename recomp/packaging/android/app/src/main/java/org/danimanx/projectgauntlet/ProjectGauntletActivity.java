package org.danimanx.projectgauntlet;

import android.app.AlertDialog;
import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.view.View;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.CountDownLatch;
import org.libsdl.app.SDLActivity;

public class ProjectGauntletActivity extends SDLActivity {
    private static final int REQ_PICK_DISC_TREE = 4001;

    private volatile CountDownLatch discLatch;
    private volatile String discResult = "";

    private static class DocItem {
        final String name;
        final Uri uri;
        final long size;
        DocItem(String name, Uri uri, long size) {
            this.name = name;
            this.uri = uri;
            this.size = size;
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {
            "SDL3",
            "main"
        };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        applyImmersiveMode();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            applyImmersiveMode();
        }
    }

    @SuppressWarnings("deprecation")
    private void applyImmersiveMode() {
        View decor = getWindow().getDecorView();
        decor.setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_FULLSCREEN
        );
    }

    // Called via JNI from C++ SDLThread when no disc image is found yet.
    // Prompts the user to pick the folder containing Thunder Force V (Japan) .cue/.bin files,
    // copies them into the app's private disc/ folder with a progress dialog, and returns
    // the absolute path to the copied .cue (or "" if cancelled).
    public String pickAndCopyDiscFolder() {
        discResult = "";
        discLatch = new CountDownLatch(1);
        runOnUiThread(() -> showDiscPrompt(
            "Thunder Force V Disc Required",
            "ProjectGauntlet does not include game files.\n\n"
            + "Select the folder containing your Thunder Force V (Japan, T-1811G) .cue and .bin files. "
            + "ProjectGauntlet will copy them into its private disc/ folder once so you can play anytime."
        ));
        try {
            discLatch.await();
        } catch (InterruptedException ignored) {
            Thread.currentThread().interrupt();
        }
        return discResult != null ? discResult : "";
    }

    private void showDiscPrompt(String title, String message) {
        new AlertDialog.Builder(this)
            .setTitle(title)
            .setMessage(message)
            .setCancelable(false)
            .setPositiveButton("Choose Folder", (d, w) -> launchFolderPicker())
            .setNegativeButton("Quit", (d, w) -> finishDiscPick(""))
            .show();
    }

    private void launchFolderPicker() {
        try {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            startActivityForResult(intent, REQ_PICK_DISC_TREE);
        } catch (Exception e) {
            showDiscPrompt("Folder Picker Unavailable",
                "Could not open Android folder picker: " + e.getMessage()
                + "\n\nPlace your .cue/.bin files in:\n" + getDiscDir().getAbsolutePath());
        }
    }

    private void finishDiscPick(String path) {
        discResult = path != null ? path : "";
        CountDownLatch latch = discLatch;
        if (latch != null) latch.countDown();
    }

    private File getDiscDir() {
        File base = getExternalFilesDir(null);
        if (base == null) base = getFilesDir();
        File discDir = new File(base, "disc");
        if (!discDir.exists()) discDir.mkdirs();
        return discDir;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == REQ_PICK_DISC_TREE) {
            if (resultCode != RESULT_OK || data == null || data.getData() == null) {
                showDiscPrompt("No Folder Selected",
                    "Please select the folder containing Thunder Force V (Japan).cue and its Track .bin files.");
                return;
            }
            Uri treeUri = data.getData();
            try {
                getContentResolver().takePersistableUriPermission(
                    treeUri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
            } catch (Exception ignored) {
            }
            copyDiscFromTree(treeUri);
            return;
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    private List<DocItem> listDiscFiles(Uri treeUri, String parentDocId, List<String> subDirsOut) {
        List<DocItem> items = new ArrayList<>();
        ContentResolver cr = getContentResolver();
        Uri childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, parentDocId);
        String[] proj = new String[] {
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE,
            DocumentsContract.Document.COLUMN_SIZE
        };
        try (Cursor c = cr.query(childrenUri, proj, null, null, null)) {
            if (c == null) return items;
            while (c.moveToNext()) {
                String docId = c.getString(0);
                String name = c.getString(1);
                String mime = c.getString(2);
                long size = c.isNull(3) ? 0L : c.getLong(3);
                if (name == null) continue;
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (subDirsOut != null) subDirsOut.add(docId);
                    continue;
                }
                String lo = name.toLowerCase(Locale.US);
                if (lo.endsWith(".cue") || lo.endsWith(".bin") || lo.endsWith(".iso")) {
                    Uri docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId);
                    items.add(new DocItem(name, docUri, Math.max(0L, size)));
                }
            }
        } catch (Exception ignored) {
        }
        return items;
    }

    private static boolean hasDiscEntry(List<DocItem> items) {
        for (DocItem it : items) {
            String lo = it.name.toLowerCase(Locale.US);
            if (lo.endsWith(".cue") || lo.endsWith(".iso")) return true;
        }
        return false;
    }

    private void copyDiscFromTree(Uri treeUri) {
        final int pad = (int) (20 * getResources().getDisplayMetrics().density);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(pad, pad, pad, pad);

        final TextView statusText = new TextView(this);
        statusText.setText("Scanning selected folder...");
        box.addView(statusText);

        final ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setIndeterminate(true);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.topMargin = pad / 2;
        box.addView(bar, lp);

        final AlertDialog progressDlg = new AlertDialog.Builder(this)
            .setTitle("Importing Thunder Force V Disc")
            .setView(box)
            .setCancelable(false)
            .create();
        progressDlg.show();

        new Thread(() -> {
            try {
                String rootDocId = DocumentsContract.getTreeDocumentId(treeUri);
                List<String> subDirs = new ArrayList<>();
                List<DocItem> files = listDiscFiles(treeUri, rootDocId, subDirs);
                if (!hasDiscEntry(files)) {
                    for (String subId : subDirs) {
                        List<DocItem> subFiles = listDiscFiles(treeUri, subId, null);
                        if (hasDiscEntry(subFiles)) {
                            files = subFiles;
                            break;
                        }
                    }
                }
                if (!hasDiscEntry(files)) {
                    runOnUiThread(() -> {
                        progressDlg.dismiss();
                        showDiscPrompt("Disc Files Not Found",
                            "No .cue or .iso file was found in the selected folder.\n\n"
                            + "Please extract your Thunder Force V (Japan) archive first and select the folder containing the .cue and .bin files.");
                    });
                    return;
                }

                long totalBytes = 0;
                for (DocItem it : files) totalBytes += it.size;
                final long totalMB = Math.max(1L, totalBytes / (1024L * 1024L));
                final int totalCount = files.size();

                File discDir = getDiscDir();
                File[] existing = discDir.listFiles();
                if (existing != null) {
                    for (File old : existing) {
                        String lo = old.getName().toLowerCase(Locale.US);
                        if (lo.endsWith(".cue") || lo.endsWith(".bin") || lo.endsWith(".iso")) {
                            old.delete();
                        }
                    }
                }

                runOnUiThread(() -> {
                    bar.setIndeterminate(false);
                    bar.setMax(1000);
                    bar.setProgress(0);
                });

                byte[] buf = new byte[256 * 1024];
                long copiedBytes = 0;
                String cuePath = "";
                String isoPath = "";
                ContentResolver cr = getContentResolver();

                for (int i = 0; i < totalCount; i++) {
                    DocItem it = files.get(i);
                    final int idx = i + 1;
                    final String fname = it.name;
                    File outFile = new File(discDir, it.name);
                    try (InputStream in = cr.openInputStream(it.uri);
                         FileOutputStream out = new FileOutputStream(outFile)) {
                        if (in == null) throw new Exception("Cannot open " + it.name);
                        int n;
                        long lastUi = 0;
                        while ((n = in.read(buf)) > 0) {
                            out.write(buf, 0, n);
                            copiedBytes += n;
                            long now = System.currentTimeMillis();
                            if (now - lastUi >= 120) {
                                lastUi = now;
                                final long curMB = copiedBytes / (1024L * 1024L);
                                final int pct = totalBytes > 0
                                    ? (int) Math.min(1000L, (copiedBytes * 1000L) / totalBytes)
                                    : (idx * 1000) / totalCount;
                                runOnUiThread(() -> {
                                    bar.setProgress(pct);
                                    statusText.setText(String.format(Locale.US,
                                        "Copying (%d/%d): %s\n%d MB / %d MB",
                                        idx, totalCount, fname, curMB, totalMB));
                                });
                            }
                        }
                    }
                    String lo = it.name.toLowerCase(Locale.US);
                    if (lo.endsWith(".cue") && cuePath.isEmpty()) cuePath = outFile.getAbsolutePath();
                    else if (lo.endsWith(".iso") && isoPath.isEmpty()) isoPath = outFile.getAbsolutePath();
                }

                final String finalPath = !cuePath.isEmpty() ? cuePath : isoPath;
                runOnUiThread(() -> {
                    progressDlg.dismiss();
                    applyImmersiveMode();
                    finishDiscPick(finalPath);
                });
            } catch (Exception e) {
                final String err = e.getMessage() != null ? e.getMessage() : e.toString();
                runOnUiThread(() -> {
                    progressDlg.dismiss();
                    showDiscPrompt("Copy Failed",
                        "Failed to copy disc files: " + err + "\n\nCheck free storage (~600 MB needed) and try again.");
                });
            }
        }, "ProjectGauntletDiscCopy").start();
    }
}
