// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>

namespace psii::app {
// How play keeps up with the sound, one line for each minute. A frame is late
// when the game and the drawing take longer than the sound it brings lasts.
// The queue absorbs a few of those. A gap is a silence that could be heard.
class Pace {
    using Clock=std::chrono::steady_clock;
    Clock::time_point started{},resumed{};
    unsigned frames{},late{},rate{};
    double work{},sound{},longest{};
    std::uint64_t queue{},gaps{},gaps_before{};
    void clear() {
        started={};
        frames=late=0;
        work=sound=longest=0;
    }
public:
    // now: before waiting for the sound. holds: seconds of sound in this frame.
    // left: samples still in the queue before it.
    void frame(Clock::time_point now,unsigned speed,double holds,std::uint64_t left,std::uint64_t total_gaps) {
        if(speed!=rate) {report();rate=speed;}
        if(!frames) {started=resumed;queue=left;}
        const double took=std::chrono::duration<double>(now-resumed).count();
        ++frames;
        late+=took>holds;
        work+=took;
        sound+=holds;
        longest=std::max(longest,took);
        queue=std::min(queue,left);
        gaps=total_gaps;
        if(now-started>=std::chrono::minutes(1)) report();
    }
    void resume(Clock::time_point now) {resumed=now;}
    void report() {
        if(frames) std::cout<<"Pace "<<rate<<"x: "<<frames<<" frames, "<<sound<<" s of sound, work "
            <<int(100*work/sound+.5)<<"%, longest "<<longest*1000<<" ms, late "<<late<<", queue "
            <<queue<<", gaps "<<gaps-gaps_before<<std::endl;
        gaps_before=gaps;
        clear();
    }
};
} // namespace psii::app
