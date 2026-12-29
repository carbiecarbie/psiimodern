// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>

namespace psii::app {
enum class Level : unsigned char { Flat, Light, High };
enum class View : unsigned char { None, Battle, Field };

// Lowers the 3D when a phone cannot draw it and keep the pace of the game. It
// compares the time that each picture took with the time that its sound lasts,
// watches how much sound is left, and knows nothing else about the game. It never raises the level by itself,
// or the picture would switch back and forth. It remembers what fits at each
// speed, for battles and exploration apart, until the program ends or the
// player chooses again.
class Adjuster {
    struct Moment {double took{},holds{};};     // about one picture on the screen
    // The sound that waits lasts 64 ms, so a real overload must be recognized
    // in a few pictures. Little sound left alone means nothing, since one stop
    // of the phone does that too. The last pictures must also have taken all
    // of their time.
    static constexpr double begin=.1;           // seconds of play that do not count
    static constexpr double recent=.25,low=.032;
    // With almost no time to spare, any small delay would be heard.
    static constexpr double settle=.75,longest=2,full=.95;
    std::array<std::array<Level,2>,3> limits{};
    std::array<Moment,128> moments{};           // the last two seconds and a little more
    unsigned count{},speed{};
    double ready{};
    Moment now{};
    View view{};
    static unsigned at(unsigned speed) {return std::min(speed/2,2u);}
    // How much of the last seconds of sound the work took, without the
    // slowest picture: another program or a new place can delay one. Zero
    // while there are not enough of them.
    double load(double seconds) const {
        Moment sum,worst;
        for(unsigned i=count;i && count-i<moments.size() && sum.holds<seconds;) {
            const auto& m=moments[--i%moments.size()];
            sum.took+=m.took;
            sum.holds+=m.holds;
            if(m.took>worst.took) worst=m;
        }
        return sum.holds<seconds || sum.holds<=worst.holds?0:(sum.took-worst.took)/(sum.holds-worst.holds);
    }
public:
    Adjuster() {forget();}
    // The player chose again, so everything may be tried.
    void forget() {
        for(auto& l:limits) l.fill(Level::High);
        pause();
    }
    // Play stopped or something else changed. Its first moments are not typical.
    void pause() {
        count=0;
        ready=0;
        now={};
    }
    Level limit(View v,unsigned speed) const {
        return v==View::None?Level::High:limits[at(speed)][v==View::Field];
    }
    // One frame of the game with this view on the screen, drawn at this level.
    // Left is the sound that still waited when it arrived, in seconds like the
    // others. True when the level went down.
    bool frame(View seen,Level drawn,unsigned rate,double took,double holds,double left) {
        if(seen!=view || rate!=speed) {
            pause();
            view=seen;
            speed=rate;
        }
        if(view==View::None || drawn==Level::Flat || holds<=0) return false;
        // At 2x and 4x only one frame in two or four is drawn. Judge them together.
        now.took+=took;
        now.holds+=holds;
        if(now.holds<1/61.) return false;
        const auto m=now;
        now={};
        if((ready+=m.holds)<begin) return false;
        // A few very slow pictures say little too.
        moments[count++%moments.size()]={std::min(m.took,2*m.holds),m.holds};
        if(!(left<low && load(recent)>=1) && !(ready>=settle+longest && load(longest)>=full)) return false;
        const auto next=drawn==Level::High?Level::Light:Level::Flat;
        // What does not fit now fits even less at a higher speed.
        for(unsigned i=at(speed);i<limits.size();++i) {
            auto& l=limits[i][view==View::Field];
            l=std::min(l,next);
        }
        pause();
        return true;
    }
};
} // namespace psii::app
