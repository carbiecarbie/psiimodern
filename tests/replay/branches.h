// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/replay.h"
#include "../check.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <fstream>
#include <iostream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace verification {

// One recording of a family and the route whose first frames it repeats.
struct Branch {
    std::string name,parent;
    unsigned frame{};
    psii::Replay pad;
    std::vector<std::size_t> children;
};
[[noreturn]] inline void refuse(const std::string& name,const std::string& why) {
    throw std::runtime_error("Branch "+name+" refused: "+why);
}
// Several routes print at once. An empty name is a route on its own.
inline void say(const std::string& name,const std::string& text) {
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    if(!name.empty()) std::cout<<name<<": ";
    std::cout<<text<<std::endl;
}

// The checked list of a family and the queue that runs it.
class Branches {
    std::mutex mutex;
    std::condition_variable changed;
    std::set<std::size_t> ready{0};
    unsigned running{},finished{};
    std::atomic<bool> stop{};
    std::string error;
    struct Stopped {};

    // The last frame whose state depends only on inputs both recordings
    // share. The state after frame f has already latched the pad for f+1.
    static unsigned shared(const psii::Replay& a,const psii::Replay& b) {
        auto pad=[](const psii::Replay& r,unsigned f) {return f<r.limit ? unsigned(r.at(f)) : 0u;};
        const unsigned end=std::min(a.limit,b.limit);
        unsigned f=0;
        while(f<end && pad(a,f)==pad(b,f)) ++f;
        return f ? f-1 : 0; // so both routes still have a frame to run
    }
public:
    std::vector<Branch> list;

    // Each line: name, parent or "-", frame and recording. All routes start
    // from one cartridge. A recording made from another fails its identity.
    Branches(const std::filesystem::path& file,const psii::Image& image,std::string_view rom) {
        std::ifstream in(file,std::ios::binary);
        std::string line;
        while(std::getline(in,line)) {
            std::istringstream row(line);
            Branch b;
            std::string tape;
            CHECK((row>>b.name>>b.parent>>b.frame) && row.get()==' ' && std::getline(row,tape));
            CHECK(b.name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")==std::string::npos);
            b.pad=psii::Replay::load(reinterpret_cast<const char8_t*>(tape.c_str()),image,rom);
            CHECK(b.pad.original());
            if(list.empty()) CHECK(b.parent=="-" && !b.frame);
            else {
                Branch* donor{};
                for(auto& other:list) {
                    CHECK(other.name!=b.name);
                    if(other.name==b.parent) donor=&other;
                }
                CHECK(donor);
                const auto last=shared(b.pad,donor->pad);
                if(!last || b.frame!=last || b.frame<=donor->frame)
                    refuse(b.name,"frame "+std::to_string(b.frame)+" listed, "+std::to_string(last)+" shared");
                donor->children.push_back(list.size());
            }
            list.push_back(std::move(b));
        }
        CHECK(in.eof() && !list.empty());
    }
    bool due(std::size_t id,unsigned f) const {
        for(auto child:list[id].children) if(list[child].frame==f) return true;
        return false;
    }
    // Leave at the next frame once another route has failed.
    void proceed() const { if(stop) throw Stopped{}; }
    // Start nothing more. A failing route calls this before it closes its
    // files and threads, which can take longer than starting a queued copy.
    // Return whether this was the first call.
    bool halt() {
        bool first;
        {
            std::lock_guard lock(mutex);
            first=!stop;
            stop=true;
        }
        changed.notify_all();
        return first;
    }
    // The copy is complete and checked. Listed order is the priority.
    void release(std::size_t id) {
        {
            std::lock_guard lock(mutex);
            proceed();
            ready.insert(id);
        }
        changed.notify_all();
    }
    template<class Task> void run(unsigned jobs,Task task) {
        std::vector<std::thread> pool;
        for(unsigned i=0;i<jobs;++i) pool.emplace_back([&]{
            for(;;) {
                std::unique_lock lock(mutex);
                changed.wait(lock,[&]{return stop || !ready.empty() || !running;});
                if(stop || ready.empty()) return;
                const auto id=*ready.begin();
                ready.erase(ready.begin());
                ++running;
                lock.unlock();
                std::string why;
                bool done=false;
                try {task(id);done=true;}
                catch(const Stopped&) {}
                catch(const std::exception& e) {why=list[id].name+": "+e.what();}
                lock.lock();
                if(!why.empty()) {
                    if(error.empty()) error=why;
                    stop=true;
                }
                finished+=done;
                --running;
                lock.unlock();
                changed.notify_all();
            }
        });
        for(auto& t:pool) t.join();
        if(!error.empty()) throw std::runtime_error(error);
        CHECK(finished==list.size());
    }
};
} // namespace verification
