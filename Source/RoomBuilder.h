#pragma once
// Works out the response of "Eigener Raum" and hands it to the effect chain: in a thread of its own while knobs are turned (the newest request wins), at once where
// the caller must be able to rely on it (preset, start of playback, a mixdown). Never called by the audio thread. Own code.
// A recorded room takes seconds to work out. The last few are kept, so undo and a new start of the audio have theirs at once.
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
    ~RoomBuilder() { { const std::lock_guard<std::mutex> l (lock); quit = true; if (currentCancel) currentCancel->store (true, std::memory_order_release); } wake.notify_all(); if (worker.joinable()) worker.join(); }
    enum class When { later, quick, now };                                // quick: at once if that costs next to nothing (a sound of the library that is not brought up front, or a room that is still known), otherwise later
    // the response of these settings; now: it lies ready when this returns
    void ask (const RoomRequest& q, When when)
    {
        std::unique_lock<std::mutex> l (lock); const bool now = when == When::now || (when == When::quick && ((q.sound != nullptr && ! q.front) || ! q.any() || find (q) != nullptr));
        if (known && q == last) { if (now) wake.wait (l, [this] { return done == number; }); return; }
        const bool other = ! known || q.sound != last.sound || q.take[0] != last.take[0] || q.take[1] != last.take[1];
        if (currentCancel) currentCancel->store (true, std::memory_order_release);
        auto cancel = std::make_shared<std::atomic<bool>> (false);
        currentCancel = cancel;
        known = true; last = q; const uint64_t mine = ++number;
        if (now) { pending = false; l.unlock(); build (q, mine, cancel); return; }
        if (when == When::quick && other) { auto none = std::make_unique<RoomPlan>(); none->rate = q.rate; box.put (std::move (none)); }      // a new set of effects: rather no room for a moment than the one of the set before
        pending = true; if (! worker.joinable()) worker = std::thread ([this] { run(); });
        l.unlock(); wake.notify_all();
    }
    void forget() { const std::lock_guard<std::mutex> l (lock); known = false; }      // the chain has been prepared anew: whatever it had is gone
    void clean() noexcept { box.clean(); }                                           // deletes responses the audio thread has given back
    bool busy() const { const std::lock_guard<std::mutex> l (lock); return known && done != number; }
    double seconds() const { const std::lock_guard<std::mutex> l (lock); return real; }      // how long the response that was built last really rings

private:
    void build (const RoomRequest& q, uint64_t mine, const std::shared_ptr<std::atomic<bool>>& cancel)
    {
        std::unique_ptr<RoomPlan> plan; double s = 0;
        try
        {
            std::shared_ptr<const RoomImpulse> x; { const std::lock_guard<std::mutex> l (lock); x = find (q); }
            if (x == nullptr) { x = std::make_shared<const RoomImpulse> (makeRoomImpulse (q, cancel.get())); if (quit || cancel->load (std::memory_order_acquire)) return; if ((q.sound == nullptr || q.front) && q.any()) { const std::lock_guard<std::mutex> l (lock); if (kept.size() >= 4) kept.erase (kept.begin()); kept.emplace_back (q, x); } }
            s = x->l.empty() ? 0.0 : x->seconds; plan = RoomPlan::make (*x, q.rate, q.reverse);
        }
        catch (const std::bad_alloc&) {}
        const std::lock_guard<std::mutex> l (lock);
        if (mine == number) { if (plan != nullptr) box.put (std::move (plan)); real = s; done = mine; wake.notify_all(); }
    }
    std::shared_ptr<const RoomImpulse> find (const RoomRequest& q) const noexcept { for (auto& k : kept) if (k.first == q) return k.second; return {}; }      // under the lock
    void run()
    {
        std::unique_lock<std::mutex> l (lock);
        for (;;)
        {
            wake.wait (l, [this] { return quit || pending; }); if (quit) return;
            pending = false; const auto q = last; const uint64_t mine = number; const auto cancel = currentCancel; l.unlock(); build (q, mine, cancel); l.lock();
        }
    }
    RoomExchange& box; mutable std::mutex lock; std::condition_variable wake; std::thread worker; RoomRequest last; uint64_t number = 0, done = 0; bool known = false, pending = false; std::atomic<bool> quit { false }; std::shared_ptr<std::atomic<bool>> currentCancel; double real = 0;
    std::vector<std::pair<RoomRequest, std::shared_ptr<const RoomImpulse>>> kept;
};
}
