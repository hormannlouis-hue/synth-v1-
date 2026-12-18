// Command line front end of the own wavetable generator: writes every table as a 32-bit float mono WAV (32 frames x 2048 samples,
// the layout wavetable editors read) so the tables can be inspected. Usage: WTSynthWtGen <outdir> [seed]
#include "WtGen.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <vector>

static void put32 (FILE* f, uint32_t v) { std::fwrite (&v, 4, 1, f); }
static void put16 (FILE* f, uint16_t v) { std::fwrite (&v, 2, 1, f); }

int main (int argc, char** argv)
{
    if (argc < 2) { std::puts ("usage: WTSynthWtGen <outdir> [seed]"); return 1; }
    const uint32_t seed = argc > 2 ? (uint32_t) std::strtoul (argv[2], nullptr, 10) : wts::wtgen::kDefaultSeed;
    for (int i = 0; i < wts::wtgen::kNumTables; ++i)
    {
        std::vector<float> fr; wts::wtgen::generate (i, seed, fr);
        std::string name = std::string (argv[1]) + "/" + std::to_string (i + 1) + "_" + wts::wtgen::tableName (i) + ".wav";
        for (auto& c : name) if (c == ' ') c = '_';
        FILE* f = std::fopen (name.c_str(), "wb"); if (f == nullptr) { std::printf ("cannot write %s\n", name.c_str()); return 2; }
        const uint32_t bytes = (uint32_t) (fr.size() * 4);
        std::fwrite ("RIFF", 1, 4, f); put32 (f, 36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f); put32 (f, 16); put16 (f, 3); put16 (f, 1);
        put32 (f, 48000); put32 (f, 48000 * 4); put16 (f, 4); put16 (f, 32); std::fwrite ("data", 1, 4, f); put32 (f, bytes);
        std::fwrite (fr.data(), 4, fr.size(), f); std::fclose (f);
    }
    std::printf ("wrote %d tables (seed %u)\n", wts::wtgen::kNumTables, (unsigned) seed);
    return 0;
}
