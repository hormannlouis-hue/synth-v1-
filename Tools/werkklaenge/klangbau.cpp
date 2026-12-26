// Werkklaenge: turns recordings into models with the same analysis as the plugin. Command line tool, not part of the plugin.
//   klangbau messen <auftrag.tsv> <bericht.csv>              measure only (first 4 s like docs/Klangliste.csv, and the whole length used)
//   klangbau bauen  <auftrag.tsv> <bericht.csv> <ziel.wtlib>  build the library file
// auftrag.tsv, one line per file: id <tab> name <tab> category <tab> note <tab> file <tab> root hint in Hz (0 = none) <tab> root to use in Hz (0 = measured) <tab> longest length in s
#include "SoundStore.h"
#include <atomic>
#include <cstdio>
#include <map>
#include <thread>

struct Job { juce::StringArray f; wts::spec::Model model; wts::spec::AnalysisInfo info; double secAll = 0, dist4H = -1, dist4F = -1, hz4 = 0; float share = 0; juce::String error; };

static void run (Job& j, bool build)
{
    wts::AudioClip clip; juce::String why; if (! wts::readAudioFile (juce::File (j.f[4]), clip, why, 60.0)) { j.error = why; return; }
    { float pk = 0; for (float v : clip.mono) pk = std::max (pk, std::abs (v)); if (pk > 1.0e-4f) for (float& v : clip.mono) v *= 0.5f / pk; }       // library files are often recorded very quietly
    j.secAll = clip.mono.size() / clip.rate; wts::spec::AnalysisOptions o; o.rootHint = j.f[5].getDoubleValue();
    {   // the first four seconds, as the prototype measured the list
        wts::spec::AnalysisOptions s = o; s.maxSeconds = 4.0; wts::spec::Model m; wts::spec::AnalysisInfo i; if (wts::spec::analyse (clip.mono.data(), (int) clip.mono.size(), clip.rate, m, i, s)) { j.dist4H = m.distH; j.dist4F = m.distF; j.hz4 = m.rootHz; }
        if (! build) { wts::spec::looksLikeChord (m, &j.share); j.model = std::move (m); j.info = i; j.error = juce::String::fromUTF8 (i.error.c_str()); return; }
    }
    { o.maxSeconds = j.f[7].getDoubleValue() > 0 ? j.f[7].getDoubleValue() : 6.0; o.keepBoth = false; }
    if (! wts::spec::analyse (clip.mono.data(), (int) clip.mono.size(), clip.rate, j.model, j.info, o)) { j.error = juce::String::fromUTF8 (j.info.error.c_str()); return; }
    if (const double use = j.f[6].getDoubleValue(); use > 0) { const float d = (float) std::log2 (use / j.model.rootHz); j.model.rootHz = (float) use; for (float& v : j.model.dev) v = j.model.usesFree (0) ? 0.0f : juce::jlimit (-2.0f, 2.0f, v - d); }       // sounds without a pitch get a key
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::puts ("klangbau messen|bauen <auftrag.tsv> <bericht.csv> [ziel.wtlib]"); return 2; }
    const bool build = juce::String (argv[1]) == "bauen"; std::vector<Job> jobs;
    for (const auto& line : juce::StringArray::fromLines (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[2])).loadFileAsString())) { Job j; j.f = juce::StringArray::fromTokens (line, "\t", ""); if (j.f.size() >= 8) jobs.push_back (std::move (j)); }
    std::atomic<size_t> next { 0 }; std::vector<std::thread> t; for (int k = 0; k < juce::jlimit (1, 4, juce::SystemStats::getNumCpus()); ++k) t.emplace_back ([&] { for (size_t i; (i = next++) < jobs.size();) run (jobs[i], build); }); for (auto& x : t) x.join();
    juce::String csv = "id;name;datei;grundton_hz;konfidenz;dauer_datei_s;dauer_modell_s;abstand4_harmonisch;abstand4_frei;abstand_harmonisch;abstand_frei;modell;kbyte;akkord;zweite_reihe;fehler\n"; int bad = 0;
    for (auto& j : jobs)
    {
        const auto& m = j.model; bad += j.error.isNotEmpty(); auto d = [] (double v, int n = 2) { return juce::String (v, n); };
        csv << j.f[0] << ";" << j.f[1] << ";" << juce::File (j.f[4]).getFileName() << ";" << d (j.error.isEmpty() ? m.rootHz : 0) << ";" << d (m.conf) << ";" << d (j.secAll) << ";" << d (j.info.seconds) << ";" << d (j.dist4H) << ";" << d (j.dist4F) << ";" << d (m.distH) << ";" << d (m.distF)
            << ";" << (m.usesFree (0) ? "frei" : "harmonisch") << ";" << (int) (m.bytes() / 1024) << ";" << (int) j.info.chord << ";" << d (j.share, 3) << ";" << j.error << "\n";
    }
    juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[3])).replaceWithText (csv); std::printf ("%d files, %d failed\n", (int) jobs.size(), bad);
    if (build && argc > 4)
    {
        std::vector<std::pair<wts::LibraryEntry, wts::spec::Sound>> lib; std::map<juce::String, size_t> at;
        for (auto& j : jobs) if (j.error.isEmpty())
        {
            if (at.count (j.f[0]) == 0) { at[j.f[0]] = lib.size(); wts::LibraryEntry e; e.id = j.f[0]; e.name = j.f[1]; e.category = j.f[2]; e.note = j.f[3]; lib.push_back ({ e, {} }); lib.back().second.name = j.f[1].toStdString(); }
            lib[at[j.f[0]]].second.zones.push_back (std::move (j.model));
        }
        for (auto& [e, s] : lib) std::sort (s.zones.begin(), s.zones.end(), [] (const auto& a, const auto& b) { return a.rootHz < b.rootHz; });
        juce::String why; const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[4])); if (! wts::SoundLibrary::write (out, lib, why)) { std::printf ("not written: %s\n", why.toRawUTF8()); return 1; }
        std::printf ("%d sounds, %.2f MB\n", (int) lib.size(), out.getSize() / 1048576.0);
    }
    return bad != 0;
}
