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

// Own presets: one file each in "Eigene Presets" next to the favourites. The name inside the file counts, the file name is only derived from it.
struct UserPreset { juce::File file; juce::String name; int category = 0; };

struct UserPresets
{
    static constexpr int kMost = 500, kMaxName = 40;
    static juce::File folder() { return Favourites::file().getSiblingFile ("Eigene Presets"); }
    // a name that every system takes: umlauts stay, path and control characters, trailing dots and the device names of Windows do not
    static juce::String fileName (const juce::String& name)
    {
        juce::String s;
        for (auto p = name.getCharPointer(); ! p.isEmpty();) { const auto c = p.getAndAdvance(); if (c >= 32 && c != 127 && ! juce::String ("\"/\\?*:|<>").containsChar (c)) s += c; }
        s = s.trim().substring (0, kMaxName).trimCharactersAtEnd (". ").trimCharactersAtStart (".");
        const auto stem = s.upToFirstOccurrenceOf (".", false, false).trim().toUpperCase();
        if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || ((stem.startsWith ("COM") || stem.startsWith ("LPT")) && stem.length() == 4 && juce::CharacterFunctions::isDigit (stem[3]))) s = "_" + s;
        return s.isEmpty() ? juce::String ("Preset") : s;
    }
    static std::vector<UserPreset> list (int categories)
    {
        std::vector<UserPreset> all;
        for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "*.wtpreset"))
        {
            if ((int) all.size() >= kMost) break;
            if (f.getSize() > (juce::int64) 64 << 20) continue;
            juce::XmlDocument doc (f); const auto head = doc.getDocumentElement (true); if (head == nullptr || ! head->hasAttribute ("presetName")) continue;
            all.push_back ({ f, head->getStringAttribute ("presetName").substring (0, kMaxName), juce::jlimit (0, categories - 1, head->getIntAttribute ("presetCategory")) });
        }
        std::sort (all.begin(), all.end(), [] (const UserPreset& a, const UserPreset& b) { return a.name.compareNatural (b.name) < 0; });
        return all;
    }
    // where a preset of this name goes: its own file if it exists (then "exists"), else a file that no other preset has
    static juce::File fileFor (const juce::String& name, int categories, bool& exists)
    {
        for (const auto& p : list (categories)) if (p.name.equalsIgnoreCase (name.trim())) { exists = true; return p.file; }
        exists = false; const auto stem = fileName (name); auto f = folder().getChildFile (stem + ".wtpreset");
        for (int i = 2; f.exists(); ++i) f = folder().getChildFile (stem + " " + juce::String (i) + ".wtpreset");
        return f;
    }
    enum class Renamed { done, taken, failed };
    // the name inside the file changes, and the file name follows it; another preset of that name is never overwritten
    static Renamed rename (const juce::File& from, const juce::String& newName, int categories)
    {
        const auto name = newName.trim().substring (0, kMaxName); if (name.isEmpty() || ! from.existsAsFile() || from.getSize() > (juce::int64) 64 << 20) return Renamed::failed;
        bool exists = false; auto to = fileFor (name, categories, exists);
        if (exists && to != from) return Renamed::taken;
        const auto xml = juce::XmlDocument::parse (from); if (xml == nullptr || ! xml->hasAttribute ("presetName")) return Renamed::failed;
        xml->setAttribute ("presetName", name); if (! to.replaceWithText (xml->toString())) return Renamed::failed;
        if (to != from) from.deleteFile();
        return Renamed::done;
    }
    static bool remove (const juce::File& f) { return f.existsAsFile() && f.hasFileExtension ("wtpreset") && (f.moveToTrash() || f.deleteFile()); }
};
}
