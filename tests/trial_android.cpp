// SPDX-License-Identifier: GPL-3.0-or-later
// Development only. Plays one recording in the visible window with real sound.
// The release build does not contain this file. See TrialActivity.
#include "app/graphics.h"
#include "app/play.h"
#include "app/platform.h"
#include <iostream>
#include <string>
#include <vector>

// Arguments: recording, interface, rate, depth, scene limit, from, to, adjust.
// See Watch in play.h. A limit of -1 keeps the usual one.
int trial(int argc,char** argv) {
    using namespace psii;
    int code=2;
    const std::string name=argc>1?argv[1]:"",view=argc>2?argv[2]:"",rate=argc>3?argv[3]:"";
    if((view=="original" || view=="enhanced") && (rate=="1" || rate=="2" || rate=="4")) {
        const auto number=[&](int i,int usual=0) {return argc>i?std::stoi(argv[i]):usual;};
        app::watch={view=="enhanced",unsigned(rate[0]-'0'),unsigned(number(4)),unsigned(number(6)),unsigned(number(7)),number(8)!=0};
        // Android can keep the program between two trials.
        static const int usual=app::scene_limit;
        app::scene_limit=number(5,-1)>=0?number(5):usual;
        const auto& folder=platform::place.folder;
        const auto save=folder/(name+".sav");
        std::vector<std::filesystem::path> all{"psiimodern","--watch",
            folder/(name.starts_with("first-")?"first.bin":"rom.bin"),folder/(name+".rec")};
        if(exists(save)) all.insert(all.end(),{"--initial",save});
        code=app::play(all);
    }
    // The computer that started this waits for the line below.
    std::cout<<"Trial "<<name<<' '<<view<<' '<<rate<<"x depth "<<app::watch.depth<<" limit "<<app::scene_limit<<" ended with "<<code<<std::endl;
    return code;
}
