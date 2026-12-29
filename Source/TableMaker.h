#pragma once
// Own wavetables, and the sets of band-limited levels that the oscillators read, are worked out in threads of their own (docs/Hybrid-Plan.md, section 5.3); the message thread or a host thread fetches them, the audio thread never waits.
#include "OwnTable.h"
#include "Wavetable.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

namespace wts::own
{
class TableStore      // one per process: what was made once is there at once for undo, presets and other instances
{
public:
    OwnTablePtr find (const std::string& key) const { const std::lock_guard<std::mutex> l (lock); const auto i = made.find (key); return i != made.end() ? i->second : nullptr; }
    void keep (const std::string& key, OwnTablePtr t)
    {
        const std::lock_guard<std::mutex> l (lock);
        const auto i = made.find (key);
        if (i != made.end()) { i->second = std::move (t); return; }
        while (made.size() >= 200 && ! order.empty()) { made.erase (order.front()); order.pop_front(); }
        order.push_back (key);
        made.emplace (key, std::move (t));
    }
private:
    mutable std::mutex lock; std::map<std::string, OwnTablePtr> made; std::deque<std::string> order;
};
template <class T> class Maker      // one job per place, a newer one replaces it
{
public:
    using Work = std::function<std::shared_ptr<T> (std::string& error)>;
    struct Done { bool here = false; std::shared_ptr<T> table; std::string error; };
    ~Maker() { { const std::lock_guard<std::mutex> l (lock); quit = true; } wake.notify_all(); ready.notify_all(); if (worker.joinable()) worker.join(); }
    void ask (int place, std::string key, Work w)
    {
        if (place < 0 || place >= (int) jobs.size()) return;
        { const std::lock_guard<std::mutex> l (lock); auto& j = jobs[(size_t) place]; if (j.key == key) return; j = { std::move (key), std::move (w), {}, ++nextGen, true }; if (! worker.joinable()) worker = std::thread ([this] { run(); }); }
        wake.notify_all(); ready.notify_all();
    }
    void drop (int place) { if (place < 0 || place >= (int) jobs.size()) return; { const std::lock_guard<std::mutex> l (lock); jobs[(size_t) place] = {}; } ready.notify_all(); }
    Done fetch (int place, const std::string& key, bool now)      // now: waits for it
    {
        if (place < 0 || place >= (int) jobs.size()) return {};
        std::unique_lock<std::mutex> l (lock); auto& j = jobs[(size_t) place]; if (j.key != key) return {}; if (now) ready.wait (l, [&] { return j.done.here || j.key != key || quit; });
        if (! j.done.here || j.key != key) return {}; const Done d = j.done; j = {}; return d;
    }
    bool busy() const { const std::lock_guard<std::mutex> l (lock); for (auto& j : jobs) if (j.waiting) return true; return false; }
private:
    struct Job { std::string key; Work work; Done done; uint64_t gen = 0; bool waiting = false; };
    void run()
    {
        std::unique_lock<std::mutex> l (lock);
        for (;;)
        {
            wake.wait (l, [this] { if (quit) return true; for (auto& j : jobs) if (j.waiting) return true; return false; }); if (quit) return;
            size_t k = 0; while (! jobs[k].waiting) ++k; const auto key = jobs[k].key; const auto work = jobs[k].work; const uint64_t gen = jobs[k].gen; l.unlock();
            Done d; d.here = true; try { d.table = work (d.error); } catch (const std::bad_alloc&) { d.error = "Zu wenig Speicher."; }
            l.lock(); if (jobs[k].key == key && jobs[k].gen == gen) { jobs[k].done = std::move (d); jobs[k].waiting = false; } l.unlock(); ready.notify_all(); l.lock();
        }
    }
    mutable std::mutex lock; std::condition_variable wake, ready; std::thread worker; std::array<Job, 5> jobs; uint64_t nextGen = 0; bool quit = false;
};
using TableMaker = Maker<const OwnTable>; using TableWork = TableMaker::Work; using SetMaker = Maker<WavetableSet>;      // one each per processor
}
