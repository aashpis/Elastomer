#include "DisplayScaling.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace elasto::ui {

#ifdef _WIN32
namespace {

// These functions exist since Windows 10 1607. They are looked up at run time so that the plugin still loads without
// them.
using GetWindowContext = HANDLE(WINAPI*)(HWND);
using GetAwareness = int(WINAPI*)(HANDLE);
using SetThreadContext_ = HANDLE(WINAPI*)(HANDLE);
using GetDpi = UINT(WINAPI*)();

constexpr int kUnaware = 0;

template <class F>
F userFunction(const char* name) {
    const HMODULE user32 = GetModuleHandleA("user32.dll");
    return user32 ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(user32, name))) : nullptr;
}

} // namespace

bool isWindowStretched(uintptr_t nativeWindow) {
    const auto contextOf = userFunction<GetWindowContext>("GetWindowDpiAwarenessContext");
    const auto awarenessOf = userFunction<GetAwareness>("GetAwarenessFromDpiAwarenessContext");
    const auto setContext = userFunction<SetThreadContext_>("SetThreadDpiAwarenessContext");
    const auto systemDpi = userFunction<GetDpi>("GetDpiForSystem");
    if (!contextOf || !awarenessOf || !setContext || !systemDpi || nativeWindow == 0)
        return false;
    if (awarenessOf(contextOf(reinterpret_cast<HWND>(nativeWindow))) != kUnaware)
        return false;
    // Windows reports 96 dpi to unaware code. Ask again as a system-aware thread to learn the real value.
    const HANDLE systemAware = reinterpret_cast<HANDLE>(static_cast<intptr_t>(-2));
    const HANDLE previous = setContext(systemAware);
    const UINT dpi = systemDpi();
    if (previous)
        setContext(previous);
    return dpi > 96;
}
#else
bool isWindowStretched(uintptr_t) {
    return false;
}
#endif

} // namespace elasto::ui
