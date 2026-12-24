// SPDX-License-Identifier: GPL-3.0-or-later
// Development only. Plays one recording in the visible window with real sound.
// The release build does not contain this file. See TrialActivity.
#include "app/play.h"
#include "app/platform.h"
#include <iostream>
#include <string>
#include <vector>

// Arguments: recording, interface, rate.
int trial(int argc,char** argv) {
    using namespace psii;
    int code=2;
    const std::string name=argc>1?argv[1]:"",view=argc>2?argv[2]:"",rate=argc>3?argv[3]:"";
    if((view=="original" || view=="enhanced") && (rate=="1" || rate=="2" || rate=="4")) {
        app::watch={view=="enhanced",unsigned(rate[0]-'0')};
        const auto& folder=platform::place.folder;
        const auto save=folder/(name+".sav");
        std::vector<std::filesystem::path> all{"psiimodern","--watch",
            folder/(name.starts_with("first-")?"first.bin":"rom.bin"),folder/(name+".rec")};
        if(exists(save)) all.insert(all.end(),{"--initial",save});
        code=app::play(all);
    }
    // The computer that started this waits for the line below.
    std::cout<<"Trial "<<name<<' '<<view<<' '<<rate<<"x ended with "<<code<<std::endl;
    return code;
}
