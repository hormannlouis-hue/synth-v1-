#pragma once
// Tests of the own wavetables (Tests/TableTest.cpp): "WTSynthHostTests table <n>" runs one part
#include "FxTest.h"
namespace tabletest
{
int count();
void run (int part, fxtest::Check check);
}
