// Colours, assets, writing on the landscape, repaint tracking and the pencil line (included by PluginEditor.cpp inside its namespace, before everything that draws).

// ---------------------------------------------------------------- assets
struct Assets
{
    Image bg   = ImageCache::getFromMemory (BinaryData::bg2x_jpg, BinaryData::bg2x_jpgSize);
    Image grain = ImageCache::getFromMemory (BinaryData::grain2x_png, BinaryData::grain2x_pngSize);
    Image knob = ImageCache::getFromMemory (BinaryData::knob2x_png, BinaryData::knob2x_pngSize);
    Image pebble = ImageCache::getFromMemory (BinaryData::pebble2x_png, BinaryData::pebble2x_pngSize);
    Image trackL = ImageCache::getFromMemory (BinaryData::track_l2x_png, BinaryData::track_l2x_pngSize);
    Image trackS = ImageCache::getFromMemory (BinaryData::track_s2x_png, BinaryData::track_s2x_pngSize);
    Image bud    = ImageCache::getFromMemory (BinaryData::bud2x_png, BinaryData::bud2x_pngSize);
    Image flower = ImageCache::getFromMemory (BinaryData::flower2x_png, BinaryData::flower2x_pngSize);
    Image bird[3] { ImageCache::getFromMemory (BinaryData::bird0_png, BinaryData::bird0_pngSize), ImageCache::getFromMemory (BinaryData::bird1_png, BinaryData::bird1_pngSize),
                    ImageCache::getFromMemory (BinaryData::bird2_png, BinaryData::bird2_pngSize) };
    Image play = ImageCache::getFromMemory (BinaryData::play_png, BinaryData::play_pngSize);
    Image stop = ImageCache::getFromMemory (BinaryData::stop_png, BinaryData::stop_pngSize);
    Typeface::Ptr hand = Typeface::createSystemTypefaceFor (BinaryData::PatrickHandRegular_ttf, BinaryData::PatrickHandRegular_ttfSize);

    // How bright the landscape is behind a place of the page (960 x 600), 0..1 linear; measured once on a coarse grid
    static constexpr int kCell = 10, kGridW = 96, kGridH = 60;
    std::vector<float> light = [this]
    {
        std::vector<float> v ((size_t) (kGridW * kGridH), 0.1f); if (! bg.isValid()) return v;
        const Image::BitmapData px (bg, Image::BitmapData::readOnly); const int w = bg.getWidth(), h = bg.getHeight();
        for (int y = 0; y < kGridH; ++y) for (int x = 0; x < kGridW; ++x)
        {
            float sum = 0.0f; constexpr int n = 5;
            for (int i = 0; i < n * n; ++i) { const auto c = px.getPixelColour (jmin (w - 1, (int) (((float) x + ((float) (i % n) + 0.5f) / n) * (float) w / kGridW)), jmin (h - 1, (int) (((float) y + ((float) (i / n) + 0.5f) / n) * (float) h / kGridH))); sum += linearLight (c); }
            v[(size_t) (y * kGridW + x)] = sum / (float) (n * n);
        }
        return v;
    }();
    static float linearLight (Colour c)
    {
        auto lin = [] (float u) { return u <= 0.04045f ? u / 12.92f : std::pow ((u + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * lin (c.getFloatRed()) + 0.7152f * lin (c.getFloatGreen()) + 0.0722f * lin (c.getFloatBlue());
    }
    float lightBehind (Rectangle<int> r) const
    {
        const int x0 = jlimit (0, kGridW - 1, r.getX() / kCell), x1 = jlimit (x0, kGridW - 1, (r.getRight() - 1) / kCell), y0 = jlimit (0, kGridH - 1, r.getY() / kCell), y1 = jlimit (y0, kGridH - 1, (r.getBottom() - 1) / kCell);
        float sum = 0.0f; for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) sum += light[(size_t) (y * kGridW + x)];
        return sum / (float) ((x1 - x0 + 1) * (y1 - y0 + 1));
    }
};

Font handFont (const Assets& a, float h) { return FontOptions (a.hand).withHeight (h); }
String u8 (const char* s) { return String (CharPointer_UTF8 (s)); }

const Colour kPaper = Colour (0xfff6f0e2), kAmber = Colour (0xfff3c97a), kInk = Colour (0xff17231c);

// Text on the landscape: paper or ink, whichever stands out more, over a breath of the other colour where that alone is under 5 : 1
String shortValue (const RangedAudioParameter& p)         // whole numbers from 100 on, fewer digits the larger the value; words stay as they are
{
    const auto t = p.getCurrentValueAsText(); if (t.isEmpty() || ! t.containsOnly ("-0123456789.")) return t.substring (0, 7);
    if (! t.containsChar ('.')) return t;
    const double v = t.getDoubleValue(), a = std::abs (v); return a >= 99.95 ? String (roundToInt (v)) : String (v, a >= 9.995 ? 1 : a >= 0.0995 || a == 0.0 ? 2 : 3);
}
struct Reading { Colour text, wash; };
Reading readingAt (const Assets& a, Rectangle<int> r)
{
    static const float paper = Assets::linearLight (kPaper) + 0.05f, ink = Assets::linearLight (kInk) + 0.05f;
    const float bg = a.lightBehind (r) + 0.05f; const bool dark = bg / ink > paper / bg; const float have = dark ? bg / ink : paper / bg;
    return { dark ? kInk : kPaper, (dark ? kPaper : kInk).withAlpha (have >= 5.0f ? 0.0f : jmin (0.5f, 0.14f * (5.0f - have) + 0.08f)) };
}
void washBehind (Graphics& g, const Reading& c, Rectangle<float> r) { if (c.wash.getAlpha() > 0) { g.setColour (c.wash); g.fillRoundedRectangle (r, 6.0f); } }
void pageText (Graphics& g, const Assets& a, const String& t, Rectangle<int> r, float h, Colour c, Justification j, bool dots)
{
    const auto f = handFont (a, h); g.setFont (f);
    if (c != kInk && c != kPaper) { g.setColour (c); g.drawText (t, r, j, dots); return; }
    const float w = jmin ((float) r.getWidth(), GlyphArrangement::getStringWidth (f, t)); if (w < 1.0f) return;
    const auto box = j.appliedToRectangle (Rectangle<float> (w, jmin (h, (float) r.getHeight())), r.toFloat()); const auto q = readingAt (a, box.getSmallestIntegerContainer());
    washBehind (g, q, box.expanded (4.0f, 0.0f)); g.setColour (q.text); g.drawText (t, r, j, dots);
}
void pageNote (Graphics& g, const Assets& a, const String& t, Rectangle<int> r, float h, int lines)      // a longer hint, one patch behind all its lines
{
    const auto f = handFont (a, h); const float w = GlyphArrangement::getStringWidth (f, t); const int need = jlimit (1, lines, (int) std::ceil (w * 1.04f / (float) r.getWidth()));
    const auto box = r.withHeight (jmin (r.getHeight(), (int) std::ceil (h * 1.12f) * need + 4)).withWidth (need > 1 ? r.getWidth() : jmin (r.getWidth(), (int) w + 6)); const Reading q { kPaper, kInk.withAlpha (0.45f) };
    washBehind (g, q, box.toFloat().expanded (6.0f, 2.0f)); g.setFont (f); g.setColour (q.text); g.drawFittedText (t, r, Justification::topLeft, lines, 0.95f);
}

// ---------------------------------------------------------------- repaint only what has changed
// The timer asks every visible widget to look(): it compares what it would draw now with what it drew last, and repaints only that place.
struct Live { virtual ~Live() = default; virtual void look() = 0; };

// The values one picture is drawn from. due(): they differ from the last repaint. painted(): what paint() really found; if a value moved between the timer and paint(),
// the next look() repaints once more, so a picture can never stay behind, even when the value has gone back by then.
template <typename T> struct Drawn
{
    T last {}; bool sure = false;
    bool due (const T& now) { if (sure && now == last) return false; last = now; sure = true; return true; }
    void painted (const T& now) { if (! (now == last)) sure = false; }
};

// Everything a page writes goes through a pen: with a Graphics it draws, without one it only lists. So the list the timer compares cannot miss a value that is drawn.
struct Written
{
    String t; Rectangle<int> r; float h = 0.0f; Colour c; int just = 0, lines = 0;
    bool operator== (const Written& o) const { return r == o.r && h == o.h && c == o.c && just == o.just && lines == o.lines && t == o.t; }
    Rectangle<int> reach() const { return r.expanded (8); }                // the wash behind a text goes up to 6 px over its place
};
struct Pen
{
    Graphics* g; const Assets& a; std::vector<Written> list;
    void text (const String& t, Rectangle<int> r, float h, Colour c, Justification j, bool dots) { list.push_back ({ t, r, h, c, j.getFlags(), 0 }); if (g != nullptr && g->clipRegionIntersects (r.expanded (8))) pageText (*g, a, t, r, h, c, j, dots); }
    void note (const String& t, Rectangle<int> r, float h, int lines) { list.push_back ({ t, r, h, {}, 0, lines }); if (g != nullptr && g->clipRegionIntersects (r.expanded (8))) pageNote (*g, a, t, r, h, lines); }
    void plain (const String& t, Rectangle<int> r, float h, Colour c, Justification j) { list.push_back ({ t, r, h, c, j.getFlags(), -1 }); if (g != nullptr && g->clipRegionIntersects (r.expanded (8))) { g->setColour (c); g->setFont (handFont (a, h)); g->drawText (t, r, j); } }
    void box (Rectangle<int> r, Colour c, float round) { list.push_back ({ {}, r, round, c, 0, -2 }); if (g != nullptr && g->clipRegionIntersects (r.expanded (2))) { g->setColour (c); g->fillRoundedRectangle (r.toFloat(), round); } }
};
struct PageList                                                             // what a page has written, and the repaint of the places that changed
{
    std::vector<Written> last; bool sure = false;
    void look (Component& page, std::vector<Written>&& now)
    {
        if (! sure || now.size() != last.size()) page.repaint();
        else for (size_t i = 0; i < now.size(); ++i) if (! (now[i] == last[i])) { page.repaint (last[i].reach()); page.repaint (now[i].reach()); }
        last = std::move (now); sure = true;
    }
    void painted (const std::vector<Written>& now)
    {
        if (now.size() != last.size()) { sure = false; return; }
        for (size_t i = 0; i < now.size(); ++i) if (! (now[i] == last[i])) { last[i].r = last[i].r.getUnion (now[i].r); last[i].h = -1.0f; }      // no text is written that small: the next look() finds a difference here
    }
};

// ---------------------------------------------------------------- pencil line
float smoothNoise (float x, float seed)
{
    return 0.5f * std::sin (x * 1.7f + seed * 12.9898f) + 0.3f * std::sin (x * 3.1f + seed * 78.233f) + 0.2f * std::sin (x * 5.3f + seed * 37.719f);
}

// Three slightly offset, wobbling passes with different weight/opacity: reads as a soft pencil line.
void pencilLine (Graphics& g, const std::vector<Point<float>>& pts, Colour c, float width, float seed)
{
    if (pts.size() < 2) return;
    for (int pass = 0; pass < 3; ++pass)
    {
        Path p;
        for (size_t i = 0; i < pts.size(); ++i)
        {
            const float t = (float) i * 0.35f + (float) pass * 3.1f;
            const Point<float> q (pts[i].x + smoothNoise (t, seed) * 0.9f, pts[i].y + smoothNoise (t + 7.0f, seed + 1.0f) * 0.9f);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        g.setColour (c.withAlpha (pass == 0 ? 0.9f : 0.32f));
        g.strokePath (p, PathStrokeType (width * (pass == 0 ? 1.0f : 0.6f), PathStrokeType::curved, PathStrokeType::rounded));
    }
}
