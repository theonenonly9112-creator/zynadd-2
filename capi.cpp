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
static volatile DWORD g_audioThread = 0;
// The chain of calls: every value on the stack that points into this DLL's code.
static void logStack (const CONTEXT* c, HMODULE module)
{
    MEMORY_BASIC_INFORMATION mem;
    const DWORD* sp = reinterpret_cast<const DWORD*> (c->Esp);
    if (! VirtualQuery (sp, &mem, sizeof (mem))) return;
    const DWORD* end = reinterpret_cast<const DWORD*> ((const char*) mem.BaseAddress + mem.RegionSize);
    const char* base = (const char*) module;
    const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*> (base + reinterpret_cast<const IMAGE_DOS_HEADER*> (base)->e_lfanew);
    const DWORD lo = (DWORD) base + nt->OptionalHeader.BaseOfCode, hi = lo + nt->OptionalHeader.SizeOfCode;
    char line[700] = "STACK";
    int used = 5, found = 0;
    for (int i = 0; i < 4096 && sp + i < end && found < 60; ++i)
        if (sp[i] >= lo && sp[i] < hi)
        {
            used += std::snprintf (line + used, sizeof (line) - used, " %lx", (unsigned long) (sp[i] - (DWORD) base));
            ++found;
        }
    zynLog (line);
}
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
        const CONTEXT* c = e->ContextRecord;
        std::snprintf (line, sizeof (line), "audio thread %lu, eax %lx ecx %lx edi %lx esi %lx", (unsigned long) g_audioThread,
                       (unsigned long) c->Eax, (unsigned long) c->Ecx, (unsigned long) c->Edi, (unsigned long) c->Esi);
        zynLog (line);
        HMODULE self = nullptr;
        if (GetModuleHandleExA (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (const char*) &logStack, &self))
            logStack (c, self);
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
API void zyn_render (void* e, float* l, float* r, int n)   { g_audioThread = GetCurrentThreadId(); static_cast<ZynEngine*> (e)->render (l, r, n); }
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
