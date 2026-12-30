#pragma once
// Tests of the order "Hybrid 4: Bewegung und Spiel" (Tests/PlayTest.cpp)
#include "FxTest.h"
namespace playtest
{
int count();
bool judgesTimes (int part);      // as in FxTest.h
void run (int part, fxtest::Check check);
}
