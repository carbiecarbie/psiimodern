// SPDX-License-Identifier: GPL-3.0-or-later
package org.psiimodern.game;

import android.content.Intent;
import android.content.pm.ActivityInfo;

// Development only. Plays a recording in the visible window:
// am start -n org.psiimodern.game.trial/org.psiimodern.game.TrialActivity --es recording battle
//   [--ez enhanced true] [--ez wide true] [--ei rate 2] [--ei depth 1] [--ei limit 672]
//   [--ei from 4400] [--ei to 6500] [--ei adjust 1]
// Depth is 0 for the flat picture, 1 for Light and 2 for High. Frames before `from`
// pass unseen. Without `adjust` the 3D never goes down, which is how to measure it.
// Start it again with --ez turn true or false to turn the picture sideways or upright.
// The cartridge and the recording are read from the folder of this app.
public final class TrialActivity extends PlayerActivity {
    @Override protected String[] getArguments() {
        String name = getIntent().getStringExtra("recording");
        if (name == null || !name.matches("[a-z0-9-]+")) return new String[0];
        return new String[] {name, getIntent().getBooleanExtra("enhanced", false) ? "enhanced" : "original",
                             number("rate", 1), number("depth", 0), number("limit", -1),
                             number("from", 0), number("to", 0), number("adjust", 0)};
    }
    private String number(String name, int usual) { return Integer.toString(getIntent().getIntExtra(name, usual)); }
    // Lying down, whatever the position of the phone and its settings.
    @Override public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        if (getIntent().getBooleanExtra("wide", false)) setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
        else super.setOrientationBis(w, h, resizable, hint);
    }
    // The screen turns while the recording goes on. The phone's own settings stay as they are.
    @Override protected void onNewIntent(Intent next) {
        super.onNewIntent(next);
        if (next.hasExtra("turn")) setRequestedOrientation(next.getBooleanExtra("turn", false)
            ? ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE : ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
    }
}
