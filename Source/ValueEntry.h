#pragma once
// Typing a value into a knob or slider: what the entry shows first and what a typed text means. Pure, tested in Tests/FixTest.cpp.
#include <juce_audio_processors/juce_audio_processors.h>

namespace wts::entry
{
// Controls whose value the window writes in percent, in the two places that do so: the main page and the page "Aufnahme".
// The same parameter can stand elsewhere as a plain number (drive on the effect page), so the place decides, not the id alone.
inline bool percentOnMainPage (const juce::String& id)
{
    return id == "resonance" || id == "drive" || id == "sub_level" || id == "lfo_depth" || id == "timbre_drift" || id == "amp_s" || id == "flt_s";
}
inline bool percentOnSoundPage (const juce::String& id)
{
    return id.startsWith ("spc_") && ! (id == "spc_semi" || id == "spc_formant" || id == "spc_fine" || id == "spc_tilt" || id == "spc_tempo" || id == "spc_stretch");
}

inline juce::String number (double v)          // at most four places, no empty zeros
{
    auto t = juce::String (v, 4);
    if (t.containsChar ('.')) t = t.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return t == "-0" ? juce::String ("0") : t;
}

struct Shown { juce::String text, unit; };      // unit: "", "%", "ms", "s", "Hz", "kHz", "dB", "Okt.", "st", "ct"
inline Shown shown (const juce::RangedAudioParameter& p, bool percent)
{
    const double v = (double) p.convertFrom0to1 (p.getValue()); juce::String unit = p.getLabel(); double n = v;
    if (percent) { unit = "%"; n = 100.0 * v; }
    else if (unit == "s" && v < 1.0) { unit = "ms"; n = 1000.0 * v; }
    else if (unit == "Hz" && v >= 1000.0) { unit = "kHz"; n = v / 1000.0; }
    else if (unit == "oct") unit = "Okt.";
    return { number (n) + (unit.isEmpty() ? juce::String() : " " + unit), unit };
}

// Comma or point, with or without unit. Without a unit the number means what the control shows ("before": the unit of shown()).
// false: not a number, a unit that does not fit, or outside the range of the control.
inline bool parse (const juce::String& typed, const juce::RangedAudioParameter& p, const juce::String& before, float& plain)
{
    auto t = typed.trim().toLowerCase().removeCharacters (" ").replaceCharacter (',', '.').replace ("okt.", "okt");
    const juce::String digits = t.initialSectionContainingOnly ("+-0123456789.");
    juce::String unit = t.substring (digits.length());
    const juce::String body = digits.startsWithChar ('+') || digits.startsWithChar ('-') ? digits.substring (1) : digits;
    if (! body.containsAnyOf ("0123456789") || body.containsAnyOf ("+-") || body.indexOfChar ('.') != body.lastIndexOfChar ('.')) return false;
    double v = digits.getDoubleValue();
    const auto range = p.getNormalisableRange(); const juce::String native = p.getLabel().toLowerCase();
    if (unit.isEmpty())
    {
        unit = before.toLowerCase().replace ("okt.", "okt");
        if (unit == "khz" && std::abs (v) > 20.0) unit = "hz";       // "800" while the control shows kHz
    }
    if (unit == "%") { if (native != "%") { if (range.start < -1.0f || range.end > 1.0f) return false; v /= 100.0; } }
    else if (unit == "khz" || unit == "k") { if (native != "hz") return false; v *= 1000.0; }
    else if (unit == "ms") { if (native == "s") v /= 1000.0; else if (native != "ms") return false; }
    else if (unit == "s") { if (native == "ms") v *= 1000.0; else if (native != "s") return false; }
    else if (unit == "okt" || unit == "oct") { if (native != "oct") return false; }
    else if (unit.isNotEmpty() && unit != native) return false;
    const double slack = 1.0e-6 * std::max (1.0, (double) std::abs (range.end - range.start));
    if (! (v >= (double) range.start - slack && v <= (double) range.end + slack)) return false;
    plain = (float) juce::jlimit ((double) range.start, (double) range.end, v);
    return true;
}
}
