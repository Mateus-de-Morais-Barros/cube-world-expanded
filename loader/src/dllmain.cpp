// Cube World Expanded - loader entry point.
//
// Cube.exe imports DINPUT8.dll. Windows looks in the game folder first, so this
// DLL is loaded in place of the system one. It forwards DirectInput8Create to the
// real system DLL and installs every other hook before the game's own code runs.
#include "common.h"
#include <unknwn.h>
#include <cstdio>
#include <cstdarg>
#include <ctime>

namespace cwe {

static std::wstring g_gameDir, g_cweDir;
static CRITICAL_SECTION g_logLock;
static FILE* g_log = nullptr;

const std::wstring& GameDir() { return g_gameDir; }
const std::wstring& CweDir() { return g_cweDir; }

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

void LogInit() {
    InitializeCriticalSection(&g_logLock);
    std::wstring path = g_cweDir + L"cwe.log";
    // Keep the log of the previous session (useful after a crash).
    MoveFileExW(path.c_str(), (g_cweDir + L"cwe.anterior.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    g_log = _wfopen(path.c_str(), L"w");
}

void Log(const char* fmt, ...) {
    if (!g_log) return;
    EnterCriticalSection(&g_logLock);
    SYSTEMTIME st; GetLocalTime(&st);
    fprintf(g_log, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap; va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
    LeaveCriticalSection(&g_logLock);
}

static Stats g_stats;
Stats& GetStats() { return g_stats; }

// ---------------------------------------------------------------- hook helpers
void* HookIAT(HMODULE module, const char* dll, const char* func, void* replacement) {
    auto base = (BYTE*)module;
    auto dos = (IMAGE_DOS_HEADER*)base;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); imp->Name; ++imp) {
        if (_stricmp((const char*)(base + imp->Name), dll) != 0) continue;
        auto thunk = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
        auto orig = (IMAGE_THUNK_DATA*)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        for (; orig->u1.AddressOfData; ++orig, ++thunk) {
            if (IMAGE_SNAP_BY_ORDINAL(orig->u1.Ordinal)) continue;
            auto byName = (IMAGE_IMPORT_BY_NAME*)(base + orig->u1.AddressOfData);
            if (strcmp((const char*)byName->Name, func) != 0) continue;
            DWORD old;
            VirtualProtect(&thunk->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
            void* prev = (void*)thunk->u1.Function;
            thunk->u1.Function = (ULONG_PTR)replacement;
            VirtualProtect(&thunk->u1.Function, sizeof(void*), old, &old);
            return prev;
        }
    }
    return nullptr;
}

// Replaces the start of a function (whole instructions, position independent). Returns a way to
// call the original one.
void* DetourCode(ULONG_PTR address, const unsigned char* expected, int size, void* hook) {
    auto code = (unsigned char*)address;
    if (memcmp(code, expected, (size_t)size) != 0) return nullptr;
    auto t = (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD old;
    if (!t || !VirtualProtect(code, (SIZE_T)size, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    memcpy(t, code, (size_t)size);
    t[size] = 0xE9;
    int back = (int)((ULONG_PTR)(code + size) - (ULONG_PTR)(t + size + 5)), to = (int)((ULONG_PTR)hook - (ULONG_PTR)(code + 5));
    memcpy(t + size + 1, &back, 4);
    code[0] = 0xE9;
    memcpy(code + 1, &to, 4);
    for (int i = 5; i < size; ++i) code[i] = 0x90;
    VirtualProtect(code, (SIZE_T)size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, (SIZE_T)size);
    return t;
}

void* HookVTable(void* comObject, int index, void* replacement) {
    void** vtbl = *(void***)comObject;
    if (vtbl[index] == replacement) return nullptr;  // already hooked
    DWORD old;
    VirtualProtect(&vtbl[index], sizeof(void*), PAGE_READWRITE, &old);
    void* prev = vtbl[index];
    vtbl[index] = replacement;
    VirtualProtect(&vtbl[index], sizeof(void*), old, &old);
    return prev;
}

// ---------------------------------------------------------------- dinput8 proxy
typedef HRESULT(WINAPI* DirectInput8Create_t)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
static DirectInput8Create_t g_realDirectInput8Create = nullptr;

static bool LoadRealDInput() {
    if (g_realDirectInput8Create) return true;
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring path = std::wstring(sys) + L"\\dinput8.dll";
    HMODULE real = LoadLibraryW(path.c_str());
    if (!real) { Log("ERRO: nao consegui carregar %s", Narrow(path).c_str()); return false; }
    g_realDirectInput8Create = (DirectInput8Create_t)GetProcAddress(real, "DirectInput8Create");
    return g_realDirectInput8Create != nullptr;
}

static void Init(HMODULE self) {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    g_gameDir = buf;
    g_gameDir.resize(g_gameDir.find_last_of(L"\\/") + 1);
    g_cweDir = g_gameDir + L"cwe\\";
    CreateDirectoryW(g_cweDir.c_str(), nullptr);

    LogInit();
    Log("Cube World Expanded " CWE_VERSION " carregado (%s)", Narrow(g_gameDir).c_str());
    ConfigLoad();

    if (Cfg().crashDumps) InstallCrashHandler();

    // Everything below only patches tables in memory; nothing here loads other DLLs,
    // which is not safe inside DllMain. DPI awareness is set when the window is created.
    ApplyGameOptions();
    InstallFileRedirects();
    ApplyTranslations();
    InstallWindowHooks();
    InstallD3D9Hooks();
    InstallUiHooks();
    InstallRaces();
    InstallGameplayHooks();
    InstallMovementHooks();
    InstallMapHooks();
    InstallDifficultyHooks();
    InstallCutawayHooks();
    InstallPetHooks();
    InstallEvents();
    InstallAllies();
    InstallAbilities();
    InstallStrategy();
    InstallBackground();
    InstallTrainer();
    InstallCubes();
    InstallProficiencyHooks();
    InstallWorldGenHooks();
    StartBackupThread();
    (void)self;
}

} // namespace cwe

extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE hinst, DWORD version, REFIID riid, LPVOID* out, LPUNKNOWN outer) {
    if (!cwe::LoadRealDInput()) return E_FAIL;
    HRESULT hr = cwe::g_realDirectInput8Create(hinst, version, riid, out, outer);
    if (SUCCEEDED(hr) && out && *out) cwe::OnDirectInputCreated(*out);
    return hr;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        cwe::Init(inst);
    }
    return TRUE;
}
