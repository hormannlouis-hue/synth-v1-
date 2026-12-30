#pragma once
// "In der Tonleiter spielen" (order "Hybrid 4"): every played key goes to the nearest tone of the scale, downwards when two are equally near. What a key has started, its release ends, whatever the scale
// has become in between; two keys on the same tone hold it until the last of them is let go. No JUCE, no allocation: it runs in the audio thread, in front of the arpeggiator.
#include <algorithm>
#include <cstdint>

namespace wts
{
class PlayScale
{
public:
    void reset() noexcept { for (auto& t : to) t = -1; for (auto& c : count) c = 0; moved = 0; }
    PlayScale() { reset(); }
    static int nearest (int note, int root, unsigned scale) noexcept      // scale: bit n = n semitones over the root
    {
        if ((scale & 0xFFFu) == 0) return note;
        auto in = [&] (int n) { return n >= 0 && n <= 127 && (scale >> (((n - root) % 12 + 12) % 12) & 1u) != 0; }; for (int d = 0; d < 12; ++d) { if (in (note - d)) return note - d; if (in (note + d)) return note + d; } return note;
    }
    bool busy() const noexcept { return moved > 0; }      // a key is held that sounds as another one
    // One message, changed in place. False: it is not passed on
    bool take (unsigned char* d, bool on, int root, unsigned scale) noexcept
    {
        const int st = d[0] & 0xF0, key = d[1] & 127;
        if (st == 0x90 && d[2] > 0)
        {
            const int want = on ? nearest (key, root, scale) : key; if (to[key] >= 0) { if (to[key] == want) { d[1] = (unsigned char) want; return true; } drop (key); }      // struck again without a release, on another tone: see leaves()
            to[key] = want; ++count[want]; if (want != key) ++moved; d[1] = (unsigned char) want; return true;
        }
        if (st == 0x90 || st == 0x80) { if (to[key] < 0) return true; const int was = to[key]; drop (key); d[1] = (unsigned char) was; return count[was] == 0; }
        if (st == 0xA0) { if (to[key] >= 0) d[1] = (unsigned char) to[key]; return true; }
        if (st == 0xB0 && (d[1] == 120 || d[1] == 123)) reset();
        return true;
    }
    // The tone that a key struck again would leave behind (-1 = none): the caller lets it go first
    int leaves (int key, bool on, int root, unsigned scale) const noexcept { const int was = to[key & 127]; return was >= 0 && was != (on ? nearest (key & 127, root, scale) : key & 127) && count[was] == 1 ? was : -1; }
private:
    void drop (int key) noexcept { const int was = to[key]; if (was < 0) return; --count[was]; if (was != key) --moved; to[key] = -1; }
    int to[128], count[128], moved = 0;
};
}
