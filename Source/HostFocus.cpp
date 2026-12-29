#include "HostFocus.h"

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#elif defined (__APPLE__)
 #include <objc/message.h>
 #include <objc/runtime.h>
 #include <juce_gui_basics/juce_gui_basics.h>
#elif defined (__linux__)
 #include <cstdint>
 #include <dlfcn.h>
 #include <juce_gui_basics/juce_gui_basics.h>
#else
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

namespace wts
{
#ifdef _WIN32
void* keyboardFocusNow() noexcept { return (void*) GetFocus(); }
void giveKeyboardFocusBack (void* to) noexcept { if (to != nullptr && IsWindow ((HWND) to) != 0) SetFocus ((HWND) to); }
#elif defined (__APPLE__)
void* keyboardFocusNow() noexcept
{
    using IdFn = void* (*) (void*, SEL);
    auto* cls = (void*) objc_getClass ("NSApplication");
    if (cls == nullptr) return nullptr;
    auto* app = reinterpret_cast<IdFn> (objc_msgSend) (cls, sel_registerName ("sharedApplication"));
    if (app == nullptr) return nullptr;
    return reinterpret_cast<IdFn> (objc_msgSend) (app, sel_registerName ("keyWindow"));
}

void giveKeyboardFocusBack (void* to) noexcept
{
    juce::Component::unfocusAllComponents();
    if (to == nullptr) return;
    using IdFn = void* (*) (void*, SEL);
    using BoolObjFn = signed char (*) (void*, SEL, void*);
    using VoidFn = void (*) (void*, SEL);
    using VoidObjFn = void (*) (void*, SEL, void*);
    auto* cls = (void*) objc_getClass ("NSApplication");
    if (cls == nullptr) return;
    auto* app = reinterpret_cast<IdFn> (objc_msgSend) (cls, sel_registerName ("sharedApplication"));
    if (app == nullptr) return;
    auto* windows = reinterpret_cast<IdFn> (objc_msgSend) (app, sel_registerName ("windows"));
    if (windows == nullptr) return;
    if (reinterpret_cast<BoolObjFn> (objc_msgSend) (windows, sel_registerName ("containsObject:"), to) == 0) return;
    reinterpret_cast<VoidObjFn> (objc_msgSend) (to, sel_registerName ("makeFirstResponder:"), nullptr);
    reinterpret_cast<VoidFn> (objc_msgSend) (to, sel_registerName ("makeKeyWindow"));
}
#elif defined (__linux__)
namespace
{
struct X11FocusApi
{
    using ErrHandler = int (*) (void*, void*);
    void* (*openDisplay) (const char*) = nullptr;
    int (*closeDisplay) (void*) = nullptr;
    int (*getInputFocus) (void*, unsigned long*, int*) = nullptr;
    int (*setInputFocus) (void*, unsigned long, int, unsigned long) = nullptr;
    int (*sync) (void*, int) = nullptr;
    ErrHandler (*setErrorHandler) (ErrHandler) = nullptr;
    bool ok = false;

    static const X11FocusApi& get() noexcept
    {
        static const X11FocusApi api = []
        {
            X11FocusApi a;
            void* lib = dlopen ("libX11.so.6", RTLD_LAZY | RTLD_NOLOAD);
            if (lib == nullptr) return a;
            a.openDisplay = reinterpret_cast<decltype (a.openDisplay)> (dlsym (lib, "XOpenDisplay"));
            a.closeDisplay = reinterpret_cast<decltype (a.closeDisplay)> (dlsym (lib, "XCloseDisplay"));
            a.getInputFocus = reinterpret_cast<decltype (a.getInputFocus)> (dlsym (lib, "XGetInputFocus"));
            a.setInputFocus = reinterpret_cast<decltype (a.setInputFocus)> (dlsym (lib, "XSetInputFocus"));
            a.sync = reinterpret_cast<decltype (a.sync)> (dlsym (lib, "XSync"));
            a.setErrorHandler = reinterpret_cast<decltype (a.setErrorHandler)> (dlsym (lib, "XSetErrorHandler"));
            a.ok = a.openDisplay && a.closeDisplay && a.getInputFocus && a.setInputFocus && a.sync && a.setErrorHandler;
            return a;
        }();
        return api;
    }
    static int ignoreError (void*, void*) noexcept { return 0; }
};
} // namespace

void* keyboardFocusNow() noexcept
{
    const auto& x11 = X11FocusApi::get();
    if (! x11.ok) return nullptr;
    void* dpy = x11.openDisplay (nullptr);
    if (dpy == nullptr) return nullptr;
    unsigned long win = 0; int revert = 0;
    x11.getInputFocus (dpy, &win, &revert);
    x11.closeDisplay (dpy);
    return win > 1 ? (void*) (uintptr_t) win : nullptr;
}

void giveKeyboardFocusBack (void* to) noexcept
{
    juce::Component::unfocusAllComponents();
    if (to == nullptr) return;
    const auto& x11 = X11FocusApi::get();
    if (! x11.ok) return;
    void* dpy = x11.openDisplay (nullptr);
    if (dpy == nullptr) return;
    auto oldHandler = x11.setErrorHandler (&X11FocusApi::ignoreError);
    x11.setInputFocus (dpy, (unsigned long) (uintptr_t) to, 2 /* RevertToParent */, 0 /* CurrentTime */);
    x11.sync (dpy, 0);
    x11.setErrorHandler (oldHandler);
    x11.closeDisplay (dpy);
}
#else
void* keyboardFocusNow() noexcept { return nullptr; }
void giveKeyboardFocusBack (void*) noexcept { juce::Component::unfocusAllComponents(); }
#endif
}
