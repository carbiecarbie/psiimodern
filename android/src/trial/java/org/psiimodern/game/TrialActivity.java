// SPDX-License-Identifier: GPL-3.0-or-later
package org.psiimodern.game;

import android.content.pm.ActivityInfo;

// Development only. Plays a recording in the visible window:
// am start -n org.psiimodern.game.trial/org.psiimodern.game.TrialActivity --es recording battle
//   [--ez enhanced true] [--ez wide true] [--ei rate 2]
// The cartridge and the recording are read from the folder of this app.
public final class TrialActivity extends PlayerActivity {
    @Override protected String[] getArguments() {
        String name = getIntent().getStringExtra("recording");
        if (name == null || !name.matches("[a-z0-9-]+")) return new String[0];
        return new String[] {name, getIntent().getBooleanExtra("enhanced", false) ? "enhanced" : "original",
                             Integer.toString(getIntent().getIntExtra("rate", 1))};
    }
    // Lying down, whatever the position of the phone and its settings.
    @Override public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        if (getIntent().getBooleanExtra("wide", false)) setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
        else super.setOrientationBis(w, h, resizable, hint);
    }
}
