#pragma once
// Windows: a crash of the game writes where it happened to the log (the launcher keeps it as logs\game.log). Addresses are
// offsets in the named file, to be looked up with addr2line in the unstripped program of the same build.
#ifdef _WIN32
#include <windows.h>

#include <cstdio>
#include <cstring>

namespace gt2game {

inline void LogAddress(const char* what, DWORD64 address) {
    HMODULE module = nullptr;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(address), &module))
        GetModuleFileNameA(module, path, MAX_PATH);
    const char* name = std::strrchr(path, '\\'); // the file only: a folder can hold the player's name
    std::printf("crash: %s %s+0x%llx\n", what, name ? name + 1 : path, static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(module)));
}

inline LONG WINAPI LogCrash(EXCEPTION_POINTERS* e) {
    static LONG once = 0;
    if (InterlockedExchange(&once, 1)) return EXCEPTION_CONTINUE_SEARCH;
    std::printf("crash: code 0x%08lx, thread %lu\n", e->ExceptionRecord->ExceptionCode, GetCurrentThreadId());
    LogAddress("at", reinterpret_cast<DWORD64>(e->ExceptionRecord->ExceptionAddress));
#ifdef _M_X64
    CONTEXT c = *e->ContextRecord;
    for (int i = 0; i < 24 && c.Rip; i++) {
        DWORD64 base = 0, frame = 0;
        void* handler = nullptr;
        if (auto* f = RtlLookupFunctionEntry(c.Rip, &base, nullptr)) RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &handler, &frame, nullptr);
        else if (i == 0 && c.Rsp) c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp), c.Rsp += 8; // a call to nowhere, or a leaf
        else break;
        if (c.Rip) LogAddress("from", c.Rip);
    }
#endif
    return EXCEPTION_CONTINUE_SEARCH; // Windows ends the program and keeps its own report
}

inline void LogCrashes() { SetUnhandledExceptionFilter(LogCrash); }

} // namespace gt2game
#else
namespace gt2game {
inline void LogCrashes() {}
} // namespace gt2game
#endif
