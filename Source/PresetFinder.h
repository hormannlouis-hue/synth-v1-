#pragma once
// Finding presets: what a search word matches, and the favourite programs. Favourites are stored by program number (the rule of this
// project: numbers never change and new programs are appended), one line each, the name behind it only for people who open the file.
#include <juce_core/juce_core.h>
#include <set>
#include <vector>

namespace wts::finder
{
// "Körner", "Koerner" and "Korner" are the same word: lower case, ä/ae -> a, ö/oe -> o, ü/ue -> u, ß -> ss
inline juce::String fold (const juce::String& text)
{
    auto t = text.toLowerCase();
    static const juce::juce_wchar from[] = { 0xe4, 0xf6, 0xfc, 0xc4, 0xd6, 0xdc }; static const char to[] = { 'a', 'o', 'u', 'a', 'o', 'u' };
    for (int i = 0; i < 6; ++i) t = t.replaceCharacter (from[i], (juce::juce_wchar) to[i]);
    return t.replace (juce::String::charToString (0xdf), "ss").replace ("ae", "a").replace ("oe", "o").replace ("ue", "u");
}
inline bool matches (const juce::String& word, const juce::String& text) { return word.isEmpty() || text.containsIgnoreCase (word) || fold (text).contains (fold (word)); }

// The programs that match the word (name or category) and, if asked, are favourites; those of the archive come last.
template <typename Name, typename Category, typename CategoryName>
std::vector<int> search (int programs, Name name, Category category, CategoryName categoryName, const juce::String& word, bool favouritesOnly, const std::set<int>& favourites, int archive)
{
    std::vector<int> now, old; const auto w = word.trim();
    for (int i = 0; i < programs; ++i)
    {
        const int c = category (i); if (favouritesOnly && favourites.count (i) == 0) continue;
        if (! matches (w, name (i)) && ! (c >= 0 && matches (w, categoryName (c)))) continue;
        (c == archive ? old : now).push_back (i);
    }
    now.insert (now.end(), old.begin(), old.end()); return now;
}

// The file lies next to the favourite sounds. Two instances, also in two processes, do not overwrite each other: every change reads the
// file again under a lock and writes it whole.
struct Favourites
{
    static juce::File& file() { static juce::File f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("WT Synth").getChildFile ("Lieblingspresets.txt"); return f; }      // tests point it elsewhere
    static std::set<int> read()
    {
        std::set<int> s; const auto f = file(); if (! f.existsAsFile() || f.getSize() > 200000) return s;
        juce::StringArray lines; lines.addLines (f.loadFileAsString());
        for (const auto& l : lines) if (const auto n = l.upToFirstOccurrenceOf ("\t", false, false).trim(); n.isNotEmpty() && n.containsOnly ("0123456789")) s.insert (n.getIntValue());
        return s;
    }
    static bool set (int program, const juce::String& name, bool on)
    {
        static juce::CriticalSection here; const juce::ScopedLock inThisProcess (here);
        juce::InterProcessLock others ("WTSynthFavourites"); const juce::InterProcessLock::ScopedLockType between (others);
        juce::StringArray lines; if (file().existsAsFile() && file().getSize() <= 200000) lines.addLines (file().loadFileAsString());
        for (int i = lines.size(); --i >= 0;) if (lines[i].trim().isEmpty() || lines[i].upToFirstOccurrenceOf ("\t", false, false).trim() == juce::String (program)) lines.remove (i);
        if (on) lines.add (juce::String (program) + "\t" + name);
        return file().getParentDirectory().createDirectory() && file().replaceWithText (lines.joinIntoString ("\n") + "\n");
    }
};
}
