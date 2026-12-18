// Cube World Expanded - loader
// Shared declarations used by every module of the loader DLL.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>

#define CWE_VERSION "0.1.0"

struct IDirect3DDevice9;

namespace cwe {

// ---------------------------------------------------------------- paths
// Folder that holds Cube.exe (with trailing backslash).
const std::wstring& GameDir();
// GameDir() + L"cwe\\" (created on demand).
const std::wstring& CweDir();

// ---------------------------------------------------------------- log
void LogInit();
void Log(const char* fmt, ...);

// ---------------------------------------------------------------- config
struct Config {
    // [Display]
    bool borderless = true;      // windowed + no border, covering the monitor
    int  vsync = -1;             // -1 = game decides, 0 = off, 1 = on
    int  fpsLimit = 0;           // 0 = no extra limit (the game's own limit still applies)
    int  msaa = -1;              // -1 = game decides, 0/2/4/8 = force
    int  anisotropy = 0;         // 0 = off, 2..16
    bool dpiAware = true;        // render at real pixels on high-DPI screens
    std::wstring windowTitle = L"Cube World Expanded";
    int  renderDistance = 0;     // 0 = game's option, else % written to options.cfg (10..300)
    int  gameMaxFps = 0;         // 0 = game's option, else options.cfg minTimeStep = 1000/fps

    // [Overlay]
    int  menuKey = VK_F9;
    bool showFps = false;
    int  fpsCorner = 1;          // 0 = top-left, 1 = top-right, 2 = bottom-left, 3 = bottom-right
    float uiScale = 1.0f;
    bool optionsPanel = true;    // our panel opens beside the game's options screen
    bool randomizeButton = true; // "Aleatório" button on the character creation screen
    float randomButtonX = 0.011f, randomButtonY = 0.5f;  // left edge / vertical centre, fraction of the screen

    // [Screenshots]
    int  screenshotKey = VK_F12;

    // [Saves]
    bool backupOnStart = true;
    int  backupIntervalMin = 10; // 0 = only on start
    int  backupKeep = 30;

    // [Language]
    std::wstring language = L"pt-BR"; // "en" = original texts

    // [Controller]
    bool controller = true;
    float stickDeadzone = 0.24f;
    float lookSensitivity = 18.0f;
    bool invertLookY = false;
    // Buttons -> DirectInput key codes (DIK_*) or mouse buttons (MOUSE1..MOUSE3).
    // Stored as names so the ini stays readable.
    std::string btnA = "SPACE", btnB = "LSHIFT", btnX = "R", btnY = "E";
    std::string btnLB = "1", btnRB = "2", btnBack = "M", btnStart = "ESCAPE";
    std::string btnLS = "LCONTROL", btnRS = "MOUSE3";
    std::string dpadUp = "3", dpadDown = "4", dpadLeft = "Q", dpadRight = "T";
    std::string trigLeft = "MOUSE2", trigRight = "MOUSE1";

    // [Debug]
    bool crashDumps = true;
    bool devCommands = false;   // reads cwe\\command.txt (automated tests)
};

Config& Cfg();
void ConfigLoad();
void ConfigSave();
std::wstring IniPath();

// ---------------------------------------------------------------- hooks
// Replace an entry of a module's import table. Returns the old pointer or nullptr.
void* HookIAT(HMODULE module, const char* dll, const char* func, void* replacement);
// Replace slot `index` of a COM vtable. Returns the old pointer.
void* HookVTable(void* comObject, int index, void* replacement);

// ---------------------------------------------------------------- modules
void InstallWindowHooks();       // window.cpp
void InstallD3D9Hooks();         // d3d9_hooks.cpp
void InstallFileRedirects();     // files.cpp
void ApplyTranslations();        // translate.cpp
void StartBackupThread();        // backup.cpp
void BackupNow(const char* reason);
void InstallCrashHandler();      // crash.cpp
void ApplyGameOptions();         // gameoptions.cpp

// ui_hooks.cpp
void InstallUiHooks();
void UiNewFrame();
bool GameOptionsVisible();
bool CharacterCreationVisible();
void RandomizeCharacter();
bool OverlayWantsMouse();
void OverlayEmbeddedDraw();

// window.cpp
HWND GameWindow();
void ApplyBorderless(HWND hwnd);
// Back buffer size the game asked for (used to scale mouse coordinates).
void SetBackBufferSize(int w, int h);

// overlay.cpp
bool MenuOpen();
void OverlayOnCreateDevice(IDirect3DDevice9* dev, HWND hwnd);
void OverlayOnReset(bool before);
void OverlayOnPresent(IDirect3DDevice9* dev);
LRESULT OverlayWndProc(HWND, UINT, WPARAM, LPARAM, bool* handled);
void OverlaySetStatus(const char* text);

// screenshot.cpp
void TakeScreenshot(IDirect3DDevice9* dev);

// dinput_hooks.cpp
void OnDirectInputCreated(void* di);
const char* InputModeDescription();

// controller.cpp
struct PadFrame {
    bool connected = false;
    unsigned char keys[256] = {};   // DIK codes to press
    float mouseDX = 0, mouseDY = 0;   // pixels of mouse movement since the last poll
    bool mouseBtn[3] = {};
};
void ControllerPoll(PadFrame& out);
int KeyNameToDik(const std::string& name);  // -1 unknown, 1000+n = mouse button n

// stats shared between modules
struct Stats {
    double fps = 0.0;
    double frameMs = 0.0;
    float history[120] = {};
    int historyPos = 0;
    int bbWidth = 0, bbHeight = 0;
    bool windowed = true;
    char adapter[128] = "";
    int translatedStrings = 0;
    int redirectedFiles = 0;
    char lastBackup[64] = "";
    char lastScreenshot[260] = "";
};
Stats& GetStats();

std::string Narrow(const std::wstring& w);
std::wstring Widen(const std::string& s);

} // namespace cwe
