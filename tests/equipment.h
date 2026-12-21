// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/replay.h"
#include "check.h"

// Keep the exact same power-on input for the direct test and the
// three-way console comparison, including the last neutral frames.
inline void exchange_input(psii::Replay& pad) {
    CHECK(pad.original());
    CHECK(pad.limit==3000 && !pad.at(2999));
    // Enter equipment, put the earlier piece on, visit the counter and
    // decline saving. Replace it directly, confirm and return to town.
    unsigned at=3012;
    auto press=[&](std::uint8_t key,unsigned duration,unsigned interval) {
        pad.changes.push_back({at,key});
        pad.changes.push_back({at+duration,0});
        at+=interval;
    };
    auto taps=[&](std::string_view keys) {
        for(char k:keys) press(k=='C'?64:k=='D'?2:32,3,k=='C'?56:17);
    };
    taps("CDDDDCDDCDCCBBBBBB");
    press(1,19,73);
    taps(std::string(17,'B'));
    taps("DC");
    taps(std::string(15,'B'));
    taps("CDDDDCDDCDDDDDDCC");
    taps(std::string(8,'B'));
    pad.limit=at+53;
    CHECK(pad.limit==4876);
}
