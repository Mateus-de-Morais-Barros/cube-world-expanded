// Cube World Expanded - crash dumps
// When the game crashes, a minidump is written to cwe\crashes\ so the cause can be
// inspected later (WinDbg / Visual Studio) together with cwe.log.
#include "common.h"
#include <cstdio>

namespace cwe {

struct MiniExceptionInfo { DWORD threadId; EXCEPTION_POINTERS* ptrs; BOOL clientPointers; };
typedef BOOL(WINAPI* MiniDumpWriteDump_t)(HANDLE, DWORD, HANDLE, int, MiniExceptionInfo*, void*, void*);

static LPTOP_LEVEL_EXCEPTION_FILTER g_prev = nullptr;
static volatile LONG g_inCrash = 0;

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* ep) {
    if (InterlockedExchange(&g_inCrash, 1)) return EXCEPTION_CONTINUE_SEARCH;
    HMODULE exe = GetModuleHandleW(nullptr);
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    void* addr = ep->ExceptionRecord->ExceptionAddress;
    HMODULE where = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &where);
    char mod[MAX_PATH] = "?";
    if (where) GetModuleFileNameA(where, mod, MAX_PATH);
    Log("CRASH: codigo 0x%08lX em %p (%s, offset 0x%lX; Cube.exe base %p)", code, addr, mod,
        where ? (DWORD)((BYTE*)addr - (BYTE*)where) : 0, exe);

    std::wstring dir = CweDir() + L"crashes\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t name[64];
    swprintf(name, 64, L"crash_%04d-%02d-%02d_%02d-%02d-%02d.dmp", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    HMODULE dbghelp = LoadLibraryW(L"dbghelp.dll");
    auto write = dbghelp ? (MiniDumpWriteDump_t)GetProcAddress(dbghelp, "MiniDumpWriteDump") : nullptr;
    if (write) {
        HANDLE f = CreateFileW((dir + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            MiniExceptionInfo info = { GetCurrentThreadId(), ep, FALSE };
            // MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithDataSegs
            write(GetCurrentProcess(), GetCurrentProcessId(), f, 0x40 | 0x1, &info, nullptr, nullptr);
            CloseHandle(f);
            Log("Minidump salvo: %s", Narrow(dir + name).c_str());
        }
    }
    return g_prev ? g_prev(ep) : EXCEPTION_CONTINUE_SEARCH;
}

void InstallCrashHandler() {
    g_prev = SetUnhandledExceptionFilter(OnCrash);
}

} // namespace cwe
