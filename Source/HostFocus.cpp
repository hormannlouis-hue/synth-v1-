#include "HostFocus.h"

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

namespace wts
{
#ifdef _WIN32
void* keyboardFocusNow() noexcept { return (void*) GetFocus(); }
void giveKeyboardFocusBack (void* to) noexcept { if (to != nullptr && IsWindow ((HWND) to) != 0) SetFocus ((HWND) to); }
#else
void* keyboardFocusNow() noexcept { return nullptr; }
void giveKeyboardFocusBack (void*) noexcept {}
#endif
}
