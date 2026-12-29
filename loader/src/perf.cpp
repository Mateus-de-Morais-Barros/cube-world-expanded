// Cube World Expanded - where the time of each frame goes, and how much memory is left
//
// A frame of the game thread is split in: world update, waiting for another thread (critical
// sections taken by the terrain threads), the graphics card (Present), sleeping (frame limits) and
// the rest (preparing the drawing). The slow frames go to cwe.log with their parts, so a hitch seen
// while playing can be explained later.
#include "common.h"
#include <algorithm>

namespace cwe {

enum { kWorld, kLocks, kCard, kSleep, kParts };
static DWORD g_main = 0;                       // the thread that draws
static double g_part[kParts], g_msPerTick = 0;
static const int kFrames = 8192;               // the last minute, up to 136 FPS
static float g_whole[kFrames];
static int g_count = 0;
struct Hitch { DWORD at; float ms; };
static Hitch g_hitches[256];
static int g_hitchCount = 0;
static PerfReport g_report = {};

static LONGLONG Ticks() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

typedef void(WINAPI * Enter_t)(CRITICAL_SECTION*);
typedef void(WINAPI * Sleep_t)(DWORD);
static Enter_t o_Enter = nullptr;
static Sleep_t o_Sleep = nullptr;
static bool g_inWorld = false;

static void WINAPI Hook_Enter(CRITICAL_SECTION* cs) {
    if (GetCurrentThreadId() != g_main) { o_Enter(cs); return; }
    if (TryEnterCriticalSection(cs)) return;
    LONGLONG from = Ticks();
    o_Enter(cs);
    double ms = (double)(Ticks() - from) * g_msPerTick;
    g_part[kLocks] += ms;
    if (g_inWorld) g_part[kWorld] -= ms;  // counted once
}
static void WINAPI Hook_Sleep(DWORD ms) {
    if (GetCurrentThreadId() != g_main) { o_Sleep(ms); return; }
    LONGLONG from = Ticks();
    o_Sleep(ms);
    PerfSleep((double)(Ticks() - from) * g_msPerTick);
}
void PerfSleep(double ms) { g_part[kSleep] += ms; }
void PerfCard(double ms) { g_part[kCard] += ms; }

static LONGLONG g_worldFrom = 0;
void PerfWorldBegin() { g_inWorld = GetCurrentThreadId() == g_main; if (g_inWorld) g_worldFrom = Ticks(); }
void PerfWorldEnd() { if (g_inWorld) { g_part[kWorld] += (double)(Ticks() - g_worldFrom) * g_msPerTick; g_inWorld = false; } }

static void Memory() {
    MEMORYSTATUSEX m = { sizeof(m) };
    if (!GlobalMemoryStatusEx(&m)) return;
    g_report.memoryMb = (int)((m.ullTotalVirtual - m.ullAvailVirtual) >> 20);
    g_report.memoryMaxMb = (int)((m.ullTotalVirtual + (1 << 19)) >> 20);
}

static void Report() {  // once per second
    static float sorted[kFrames];
    int n = std::min(g_count, kFrames);
    double whole = 0;
    int used = 0;
    for (; used < n && whole < 60000; ++used) {
        int i = (g_count - 1 - used) % kFrames;
        whole += g_whole[i];
        sorted[used] = g_whole[i];
    }
    if (used < 10) return;
    int worst = std::max(1, used / 100);
    std::nth_element(sorted, sorted + (used - worst), sorted + used);
    double sum = 0;
    for (int i = used - worst; i < used; ++i) sum += sorted[i];
    g_report.fps = (float)(used * 1000.0 / whole);
    g_report.lowFps = (float)(worst * 1000.0 / sum);
    DWORD now = GetTickCount();
    g_report.hitches = 0;
    for (int i = 0; i < std::min(g_hitchCount, 256); ++i) if (now - g_hitches[i].at < 60000) ++g_report.hitches;
    Memory();
}
PerfReport GetPerfReport() { return g_report; }

void PerfFrame(double ms, bool playing) {  // end of each frame, on the thread that draws
    if (!g_main) g_main = GetCurrentThreadId();
    double part[kParts];
    memcpy(part, g_part, sizeof(part));
    memset(g_part, 0, sizeof(g_part));
    static bool before = false;
    bool valid = playing && before;  // not the first frame after a loading screen
    before = playing;
    if (!valid) { g_count = 0; return; }
    double work = ms - part[kSleep];
    if (work < 0) work = 0;
    g_whole[g_count % kFrames] = (float)ms;
    static float usual = 0;
    usual = usual ? usual + ((float)work - usual) * 0.02f : (float)work;
    DWORD now = GetTickCount();
    if (++g_count > 60 && work > 40 && work > usual * 2.5f) {
        g_hitches[g_hitchCount++ % 256] = { now, (float)work };
        static DWORD last = 0;
        static int lines = 0;
        if (now - last > 1000 && lines < 300) {
            last = now;
            ++lines;
            double rest = work - part[kWorld] - part[kLocks] - part[kCard];
            Log("Travada de %.0f ms (normal %.0f): mundo %.0f, espera por outra parte do jogo %.0f, placa de video %.0f, desenho e resto %.0f",
                work, usual, part[kWorld], part[kLocks], part[kCard], rest > 0 ? rest : 0.0);
        }
    }
    for (int i = 0; i < kParts; ++i) g_report.part[i] += (float)((part[i] - g_report.part[i]) * 0.05);
    g_report.workMs += (float)((work - g_report.workMs) * 0.05);
    static DWORD lastReport = 0, lastLog = 0;
    if (now - lastReport >= 1000) { lastReport = now; Report(); }
    if (!lastLog) lastLog = now;
    if (now - lastLog >= 300000) {
        lastLog = now;
        Log("Desempenho: %.0f FPS, 1%% pior %.0f FPS, %d travadas no ultimo minuto, memoria %d de %d MB, terreno a vista %d blocos",
            g_report.fps, g_report.lowFps, g_report.hitches, g_report.memoryMb, g_report.memoryMaxMb, ViewBlocks());
    }
}

void InstallPerf() {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_msPerTick = 1000.0 / (double)f.QuadPart;
    HMODULE exe = GetModuleHandleW(nullptr);
    o_Enter = EnterCriticalSection;
    o_Sleep = Sleep;
    bool a = HookIAT(exe, "KERNEL32.dll", "EnterCriticalSection", (void*)Hook_Enter) != nullptr;
    bool b = HookIAT(exe, "KERNEL32.dll", "Sleep", (void*)Hook_Sleep) != nullptr;
    Memory();
    Log("Desempenho: medidor %s; memoria que o jogo pode usar: %d MB", a && b ? "ok" : "FALHOU", g_report.memoryMaxMb);
}

} // namespace cwe
