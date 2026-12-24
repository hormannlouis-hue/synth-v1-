#pragma once
// Tests of the effects section (docs/Effekte-Plan.md) through the real processor. Linked into WTSynthHostTests: every part is one more block there; "WTSynthHostTests fx <n>" runs one of them.
namespace fxtest
{
using Check = void (*) (bool ok, const char* what);
int count();
void run (int part, Check check);
int melodyCount(); void runMelody (int part, Check check);      // Tests/MelodyEchoTest.cpp
int moduleCount();                          // Tests/FxModuleTest.cpp: the new modules, measured through the effect chain
void runModule (int part, Check check);
int secondCount(); void runSecond (int part, Check check);      // Tests/Fx2Test.cpp: the second round (docs/Effekte-2-Plan.md)
void countMemory (bool on); long long memoryCalls();                // requests for memory on this thread while it is on (the audio thread must not make any)
}
