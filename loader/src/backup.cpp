// Cube World Expanded - automatic save backups
//
// Copies the Save folder to cwe\backups\<date>\ when the game starts and every N
// minutes while it runs (only if something changed). Old backups are pruned.
#include "common.h"
#include <shellapi.h>
#include <algorithm>

namespace cwe {

static HANDLE g_wake = nullptr;
static volatile LONG g_manualPending = 0;
static ULONGLONG g_lastSignature = 0;

static std::wstring BackupRoot() { return CweDir() + L"backups\\"; }

void BackupsOpenFolder() {
    CreateDirectoryW(BackupRoot().c_str(), nullptr);
    ShellExecuteW(nullptr, L"open", BackupRoot().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// Size + newest write time of every file in Save: cheap way to know if anything changed.
static ULONGLONG SaveSignature(int* fileCount) {
    ULONGLONG sig = 0; int n = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((GameDir() + L"Save\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) { if (fileCount) *fileCount = 0; return 0; }
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        ULONGLONG t = ((ULONGLONG)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        sig = sig * 1099511628211ULL ^ t ^ ((ULONGLONG)fd.nFileSizeLow << 7);
        ++n;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (fileCount) *fileCount = n;
    return sig;
}

static void Prune() {
    std::vector<std::wstring> dirs;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((BackupRoot() + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.') dirs.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(dirs.begin(), dirs.end());  // names start with the date, so this is chronological
    int keep = std::max(1, Cfg().backupKeep);
    for (size_t i = 0; i + keep < dirs.size(); ++i) {
        std::wstring dir = BackupRoot() + dirs[i] + L"\\";
        HANDLE f = FindFirstFileW((dir + L"*").c_str(), &fd);
        if (f != INVALID_HANDLE_VALUE) {
            do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((dir + fd.cFileName).c_str()); }
            while (FindNextFileW(f, &fd));
            FindClose(f);
        }
        RemoveDirectoryW(dir.c_str());
    }
}

static bool DoBackup(const char* reason, bool onlyIfChanged) {
    int files = 0;
    ULONGLONG sig = SaveSignature(&files);
    if (files == 0) { Log("Backup (%s): pasta Save vazia, nada a copiar", reason); return false; }
    if (onlyIfChanged && sig == g_lastSignature) return false;

    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t name[64];
    swprintf(name, 64, L"%04d-%02d-%02d_%02d-%02d-%02d_%hs", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, reason);
    CreateDirectoryW(CweDir().c_str(), nullptr);
    CreateDirectoryW(BackupRoot().c_str(), nullptr);
    std::wstring dest = BackupRoot() + name + L"\\";
    CreateDirectoryW(dest.c_str(), nullptr);

    int copied = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((GameDir() + L"Save\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (CopyFileW((GameDir() + L"Save\\" + fd.cFileName).c_str(), (dest + fd.cFileName).c_str(), FALSE)) ++copied;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    g_lastSignature = sig;
    char when[64]; wsprintfA(when, "%02d:%02d:%02d (%d arquivos)", st.wHour, st.wMinute, st.wSecond, copied);
    lstrcpynA(GetStats().lastBackup, when, sizeof(GetStats().lastBackup));
    Log("Backup (%s): %d arquivos em %s", reason, copied, Narrow(dest).c_str());
    Prune();
    return true;
}

static DWORD WINAPI BackupThread(LPVOID) {
    if (Cfg().backupOnStart) DoBackup("inicio", false);
    else g_lastSignature = SaveSignature(nullptr);
    ULONGLONG lastAuto = GetTickCount64();
    for (;;) {
        // Wake every 30 s so interval changes made in the menu apply without a restart.
        WaitForSingleObject(g_wake, 30000);
        if (InterlockedExchange(&g_manualPending, 0)) {
            bool done = DoBackup("manual", false);
            OverlaySetStatus(done ? "Backup dos saves feito" : "Nada para copiar na pasta Save");
        }
        int minutes = Cfg().backupIntervalMin;
        if (minutes > 0 && GetTickCount64() - lastAuto >= (ULONGLONG)minutes * 60000) {
            DoBackup("auto", true);
            lastAuto = GetTickCount64();
        }
    }
    return 0;
}

void BackupNow(const char*) {
    InterlockedExchange(&g_manualPending, 1);
    if (g_wake) SetEvent(g_wake);
}

void StartBackupThread() {
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE t = CreateThread(nullptr, 0, BackupThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
}

} // namespace cwe
