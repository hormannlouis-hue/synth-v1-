#pragma once
// Works out the response of "Eigener Raum" and hands it to the effect chain: in a thread of its own while knobs are turned (the newest request wins), at once where
// the caller must be able to rely on it (preset, project, start of playback). Never called by the audio thread. Own code.
#include "RoomReverb.h"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace wts
{
class RoomBuilder
{
public:
    explicit RoomBuilder (RoomExchange& b) : box (b) {}
    ~RoomBuilder() { { const std::lock_guard<std::mutex> l (lock); quit = true; } wake.notify_all(); if (worker.joinable()) worker.join(); }
    // the response of these settings; now: it lies ready when this returns
    void ask (const RoomRequest& q, bool now)
    {
        std::unique_lock<std::mutex> l (lock);
        if (known && q == last) { if (now) wake.wait (l, [this] { return done == number; }); return; }
        known = true; last = q; const uint64_t mine = ++number;
        if (now) { pending = false; l.unlock(); build (q, mine); return; }
        pending = true; if (! worker.joinable()) worker = std::thread ([this] { run(); });
        l.unlock(); wake.notify_all();
    }
    void forget() { const std::lock_guard<std::mutex> l (lock); known = false; }      // the chain has been prepared anew: whatever it had is gone
    void clean() noexcept { box.clean(); }                                           // deletes responses the audio thread has given back
    double seconds() const { const std::lock_guard<std::mutex> l (lock); return real; }      // how long the response that was built last really rings

private:
    void build (const RoomRequest& q, uint64_t mine)
    {
        std::unique_ptr<RoomPlan> plan; double s = 0;
        try { const auto impulse = makeRoomImpulse (q); s = impulse.l.empty() ? 0.0 : impulse.seconds; plan = RoomPlan::make (impulse, q.rate, q.reverse); }
        catch (const std::bad_alloc&) {}
        const std::lock_guard<std::mutex> l (lock);
        if (mine == number) { if (plan != nullptr) box.put (std::move (plan)); real = s; done = mine; wake.notify_all(); }
    }
    void run()
    {
        std::unique_lock<std::mutex> l (lock);
        for (;;)
        {
            wake.wait (l, [this] { return quit || pending; }); if (quit) return;
            pending = false; const auto q = last; const uint64_t mine = number; l.unlock(); build (q, mine); l.lock();
        }
    }
    RoomExchange& box; mutable std::mutex lock; std::condition_variable wake; std::thread worker; RoomRequest last; uint64_t number = 0, done = 0; bool known = false, pending = false, quit = false; double real = 0;
};
}
