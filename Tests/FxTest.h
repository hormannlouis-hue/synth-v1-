#pragma once
// Tests of the effects section (docs/Effekte-Plan.md) through the real processor. Linked into WTSynthHostTests: every part is one more block there; "WTSynthHostTests fx <n>" runs one of them.
namespace fxtest
{
using Check = void (*) (bool ok, const char* what);
int count();
void run (int part, Check check);
int moduleCount();                          // Tests/FxModuleTest.cpp: the new modules, measured through the effect chain
void runModule (int part, Check check);
}
