# Blood-Experiment

Zwei Bausteine des Klangkerns in [Blood](https://github.com/anomalyco/blood) (Version 0.0.26, pre-alpha):
der DC-Blocker (`Source/DcBlock.h`) und der Tiefpass des SVF (`Source/SvfFilter.h`).
Das Plugin verwendet nichts davon. `compare.cpp` vergleicht die Ausgabe mit den C++-Originalen.

Linux, mit installiertem Blood und Clang:

    cd Blood && mkdir -p build
    blood build wtsdsp.main --emit cdylib --emit-header build/wtsdsp.h -o build/libwtsdsp.so
    cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build/cmake && build/cmake/compare

Windows baut nur in der CI, siehe `.github/workflows/blood.yml`.
