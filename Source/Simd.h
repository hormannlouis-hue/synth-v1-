#pragma once
// SSE2 belongs to every x86-64 machine, so it is used without asking. No FMA, no AVX: the results have to be the same bits as the plain code,
// operation for operation. Everything built on this has a plain fallback for other processors.
#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #define WTS_SSE2 1
 #include <emmintrin.h>
#else
 #define WTS_SSE2 0
#endif
