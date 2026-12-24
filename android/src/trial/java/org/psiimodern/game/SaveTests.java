// SPDX-License-Identifier: GPL-3.0-or-later
package org.psiimodern.game;

import android.app.Activity;
import android.app.Instrumentation;
import android.os.Bundle;
import java.io.BufferedReader;
import java.io.File;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;

// Development only. Runs the save tests with the identity, limits and storage
// of an installed app, in a folder beside the profile that is then removed:
// am instrument -w org.psiimodern.game.trial/org.psiimodern.game.SaveTests
public final class SaveTests extends Instrumentation {
    @Override public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        start();
    }
    @Override public void onStart() {
        StringBuilder text = new StringBuilder();
        int code = -1;
        try {
            File home = getTargetContext().getExternalFilesDir(null);
            ProcessBuilder shell = new ProcessBuilder("/system/bin/sh", "-s");
            String programs = getTargetContext().getApplicationInfo().nativeLibraryDir;
            shell.environment().put("PROGRAMS", programs);
            shell.environment().put("LD_LIBRARY_PATH", programs);
            shell.environment().put("PLACE", new File(home, "save-tests").getPath());
            shell.redirectErrorStream(true);
            Process process = shell.start();
            try (InputStream script = getTargetContext().getAssets().open("save_tests.sh");
                 OutputStream input = process.getOutputStream()) {
                byte[] buffer = new byte[8192];
                for (int n; (n = script.read(buffer)) > 0;) input.write(buffer, 0, n);
            }
            try (BufferedReader lines = new BufferedReader(new InputStreamReader(process.getInputStream()))) {
                for (String line; (line = lines.readLine()) != null;) text.append(line).append('\n');
            }
            code = process.waitFor();
        } catch (Exception e) {
            text.append(e).append('\n');
        }
        Bundle result = new Bundle();
        result.putString(REPORT_KEY_STREAMRESULT, "\n" + text + "Save tests ended with " + code + "\n");
        finish(code == 0 ? Activity.RESULT_OK : Activity.RESULT_CANCELED, result);
    }
}
