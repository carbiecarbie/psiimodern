// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "pass.h"
#include "compare.h"
#include <barrier>
#include <bit>
#include <condition_variable>
#include <fstream>
#include <latch>
#include <mutex>
#include <thread>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace verification {

// Only a dedicated benchmark pins threads. During a shared run Windows
// may move them if another test occupies their preferred processors.
using Placement=void (*)(unsigned);
enum class Policy { Pin, Spread, Pair };
template<Policy policy>
inline void place(unsigned index) {
    static const auto cores=[] {
        DWORD_PTR allowed{},system{};
        SYSTEM_LOGICAL_PROCESSOR_INFORMATION list[256];
        DWORD bytes=sizeof(list);
        CHECK(GetProcessAffinityMask(GetCurrentProcess(),&allowed,&system));
        CHECK(GetLogicalProcessorInformation(list,&bytes));
        std::vector<DWORD_PTR> masks;
        for(unsigned i=0;i<bytes/sizeof(list[0]);++i) {
            if(list[i].Relationship!=RelationProcessorCore) continue;
            auto mask=allowed&list[i].ProcessorMask;
            if(mask) masks.push_back(mask);
        }
        return masks;
    }();
    if constexpr(policy!=Policy::Pin) return;
    if(cores.size()<8) return;
    auto mask=cores.at(index+1);
    CHECK(SetThreadAffinityMask(GetCurrentThread(),mask));
}

using Lanes=std::array<std::unique_ptr<Pass>,3>;
class Execution {
    Lanes& lanes;
    Placement placement;
    std::latch start{1};
    std::barrier<> fence{3};
    unsigned frame{};
    bool cancelled{};
    std::exception_ptr errors[3];
    std::thread threads[2];

    void run(unsigned index) noexcept {
        try {
            if(frame==1 && placement) placement(index);
            lanes[index]->advance(frame);
            if(!index) reduced=lanes[index]->pf->fingerprint();
        } catch(...) { errors[index]=std::current_exception(); }
    }
    void loop(unsigned index) {
        start.wait();
        if(cancelled) return;
        for(;;) {
            fence.arrive_and_wait();
            if(!frame) return;
            run(index);
            fence.arrive_and_wait();
        }
    }
public:
    std::string reduced;
    Execution(Lanes& group,Placement setup):lanes(group),placement(setup) {
        try {
            for(unsigned i=0;i<2;++i) threads[i]=std::thread([this,i]{loop(i+1);});
        } catch(...) {
            cancelled=true;
            start.count_down();
            for(auto& t:threads) if(t.joinable()) t.join();
            throw;
        }
        start.count_down();
    }
    ~Execution() {
        frame=0;
        fence.arrive_and_wait();
        for(auto& t:threads) t.join();
    }
    void advance(unsigned f) {
        frame=f;
        fence.arrive_and_wait();
        run(0);
        fence.arrive_and_wait();
        for(const auto& e:errors) if(e) std::rethrow_exception(e);
    }
};

// Rows checked and written so far, with the running totals they end at.
struct Committed {
    unsigned rows{};
    std::uint64_t events{},samples{};
};

// Allow only the next fixed input to compute while the prior hashes are
// compared. No result or next job is committed before that comparison.
class Writer {
    Proof job;
    std::ofstream output;
    std::mutex mutex;
    std::condition_variable changed;
    std::exception_ptr error;
    bool busy{},done{};
    unsigned written{};
    std::thread thread;

    void loop(Placement placement) try {
        if(placement) placement(6);
        std::unique_lock lock(mutex);
        for(;;) {
            changed.wait(lock,[&]{return busy || done;});
            if(done) return;
            lock.unlock();
            const auto actual=job.row();
            job.check(actual);
            output<<actual<<'\n';
            job.prior+=job.events.size();
            job.previous_samples=job.frame->samples;
            job.events.clear();
            lock.lock();
            ++written;
            busy=false;
            changed.notify_one();
        }
    } catch(...) {
        std::lock_guard lock(mutex);
        error=std::current_exception();
        changed.notify_one();
    }
public:
    // A branched route starts from a copy of its donor's checked rows.
    Writer(const fs::path& dest,Placement placement,Committed start={}):written(start.rows) {
        output.exceptions(std::ios::badbit|std::ios::failbit);
        output.open(dest,std::ios::binary|(start.rows?std::ios::app:std::ios::trunc));
        job.prior=start.events;
        job.previous_samples=start.samples;
        thread=std::thread([this,placement]{loop(placement);});
    }
    ~Writer() {
        { std::lock_guard lock(mutex); done=true; }
        changed.notify_one();
        thread.join();
    }
    void wait(unsigned count) {
        std::unique_lock lock(mutex);
        CHECK(changed.wait_for(lock,std::chrono::seconds(30),[&]{return !busy||error;}));
        if(error) std::rethrow_exception(error);
        CHECK(written==count);
    }
    // Wait for the row, then make the file agree with the counters.
    Committed settle(unsigned count) {
        wait(count);
        std::lock_guard lock(mutex);
        output.flush();
        return {written,job.prior,job.previous_samples};
    }
    // The fingerprint of the last row, which describes the submitted frame.
    std::string last_fingerprint() {
        std::lock_guard lock(mutex);
        CHECK(!busy);
        return job.fingerprint;
    }
    void submit(Pass& lane,std::string id,std::string expected,bool preserve=false) {
        std::lock_guard lock(mutex);
        if(error) std::rethrow_exception(error);
        CHECK(!busy && written+1==lane.pf->count && job.events.empty());
        if(preserve) {
            *job.frame=*lane.pf;
        } else {
            const auto count=lane.pf->count;
            const auto writes=lane.pf->writes;
            const auto samples=lane.pf->samples;
            const auto at_boundary=lane.pf->at_boundary;
            job.frame.swap(lane.pf);
            lane.pf->count=count;
            lane.pf->writes=writes;
            lane.pf->samples=samples;
            lane.pf->at_boundary=at_boundary;
        }
        job.fingerprint=std::move(id);
        job.expected=std::move(expected);
        job.events.swap(lane.events);
        busy=true;
        changed.notify_one();
    }
    void close(unsigned n) {
        wait(n);
        output.close();
    }
};
} // namespace verification
