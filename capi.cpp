// C doorway, so a plugin built with another compiler can use the engine.
#include "ZynEngine.h"
#include <windows.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <exception>
#define API extern "C" __declspec(dllexport)
static void onAbort (int)  { zynLog ("CRASH: abort() was called"); }
static void onTerminate()  { zynLog ("CRASH: std::terminate (C++ error or unjoined thread)"); std::abort(); }
// Writes where a crash happened (which module, how far in) to the log.
static LONG CALLBACK onFault (EXCEPTION_POINTERS* e)
{
    static int count = 0;
    const DWORD code = e->ExceptionRecord->ExceptionCode;
    if (count < 10 && (code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_STACK_OVERFLOW
                       || code == EXCEPTION_ILLEGAL_INSTRUCTION || code == EXCEPTION_INT_DIVIDE_BY_ZERO))
    {
        ++count;
        const char* at = (const char*) e->ExceptionRecord->ExceptionAddress;
        HMODULE module = nullptr;
        char name[MAX_PATH] = "?";
        if (GetModuleHandleExA (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, at, &module))
            GetModuleFileNameA (module, name, MAX_PATH);
        char line[512];
        std::snprintf (line, sizeof (line), "FAULT %08lx thread %lu in %s + 0x%lx", (unsigned long) code,
                       (unsigned long) GetCurrentThreadId(), name, (unsigned long) (at - (const char*) module));
        zynLog (line);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
API void zyn_log_init (const char* p)
{
    zynLogInit (p);
    zynLog ("---- engine DLL ready ----");
    std::signal (SIGABRT, onAbort);
    std::set_terminate (onTerminate);
    static void* watcher = AddVectoredExceptionHandler (0, onFault);
    (void) watcher;
}
// The DLL's own entry point. When the whole program is exiting we skip the
// C++ end-of-program cleanup (it called abort); Windows frees the memory anyway.
extern "C" BOOL WINAPI DllMainCRTStartup (HINSTANCE, DWORD, LPVOID);
extern "C" BOOL WINAPI ZynEntry (HINSTANCE module, DWORD why, LPVOID atExit)
{
    if (why == DLL_PROCESS_DETACH && atExit != nullptr)
    {
        zynLog ("DLL: program is exiting, skipping end cleanup");
        return TRUE;
    }
    return DllMainCRTStartup (module, why, atExit);
}
API void* zyn_create (int rate, int buffer)                { try { return new ZynEngine (rate, buffer); } catch (...) { return nullptr; } }
API void zyn_destroy (void* e)                             { delete static_cast<ZynEngine*> (e); }
API void zyn_render (void* e, float* l, float* r, int n)   { static_cast<ZynEngine*> (e)->render (l, r, n); }
API void zyn_set (void* e, const char* path, int v)        { static_cast<ZynEngine*> (e)->setParam (path, v); }
API void zyn_set_bpm (void* e, double bpm)                 { static_cast<ZynEngine*> (e)->setBpm (bpm); }
API int  zyn_seq_step (void* e)                            { return static_cast<ZynEngine*> (e)->seqStep(); }
API int  zyn_arp_index (void* e)                           { return static_cast<ZynEngine*> (e)->arpIndex(); }
API void zyn_midi (void* e, const unsigned char* d, int n) { static_cast<ZynEngine*> (e)->midi (d, n); }
API int zyn_wave (void* e, int slot, float* out) { return static_cast<ZynEngine*> (e)->wave (slot, out) ? 1 : 0; }
API void zyn_load (void* e, const char* f)    { static_cast<ZynEngine*> (e)->load (f); }
API int zyn_save (void* e, const char* f)     { return static_cast<ZynEngine*> (e)->save (f) ? 1 : 0; }
API void zyn_query (void* e, const char* p)   { static_cast<ZynEngine*> (e)->query (p); }
API int zyn_result (void* e, char* o, int n)  { return static_cast<ZynEngine*> (e)->result (o, n); }
// 13 when Sympathetic is built in, 12 with J23 effects (Satana..ZynMultiComp), otherwise 8.
API int zyn_fx_count()
{
#if __has_include("Effects/Sympathetic.h")
    return 13;
#elif __has_include("Effects/Satana.h")
    return 12;
#else
    return 8;
#endif
}
