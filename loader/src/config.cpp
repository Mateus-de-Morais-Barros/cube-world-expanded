// Cube World Expanded - cwe.ini (next to Cube.exe)
#include "common.h"
#include <cstdio>
#include <cwchar>

namespace cwe {

static Config g_cfg;
Config& Cfg() { return g_cfg; }

std::wstring IniPath() { return GameDir() + L"cwe.ini"; }

static int ReadInt(const wchar_t* sec, const wchar_t* key, int def) {
    return (int)GetPrivateProfileIntW(sec, key, def, IniPath().c_str());
}
static bool ReadBool(const wchar_t* sec, const wchar_t* key, bool def) {
    return ReadInt(sec, key, def ? 1 : 0) != 0;
}
static std::wstring ReadStr(const wchar_t* sec, const wchar_t* key, const std::wstring& def) {
    wchar_t buf[512];
    GetPrivateProfileStringW(sec, key, def.c_str(), buf, 512, IniPath().c_str());
    return buf;
}
static float ReadFloat(const wchar_t* sec, const wchar_t* key, float def) {
    wchar_t d[64]; swprintf(d, 64, L"%g", def);
    std::wstring s = ReadStr(sec, key, d);
    return (float)wcstod(s.c_str(), nullptr);
}
static std::string ReadName(const wchar_t* sec, const wchar_t* key, const std::string& def) {
    return Narrow(ReadStr(sec, key, Widen(def)));
}

// Accepts "F9", "0x78" or a decimal virtual key code.
static int ReadKey(const wchar_t* sec, const wchar_t* key, int def) {
    wchar_t d[16]; swprintf(d, 16, L"%d", def);
    std::wstring s = ReadStr(sec, key, d);
    if (s.size() >= 2 && (s[0] == L'F' || s[0] == L'f') && iswdigit(s[1])) {
        int n = _wtoi(s.c_str() + 1);
        if (n >= 1 && n <= 24) return VK_F1 + n - 1;
    }
    return (int)wcstol(s.c_str(), nullptr, 0);
}

static void WriteStr(const wchar_t* sec, const wchar_t* key, const std::wstring& v) {
    WritePrivateProfileStringW(sec, key, v.c_str(), IniPath().c_str());
}
static void WriteInt(const wchar_t* sec, const wchar_t* key, int v) {
    wchar_t b[32]; swprintf(b, 32, L"%d", v); WriteStr(sec, key, b);
}
static void WriteFloat(const wchar_t* sec, const wchar_t* key, float v) {
    wchar_t b[32]; swprintf(b, 32, L"%.2f", v); WriteStr(sec, key, b);
}
static std::wstring KeyName(int vk) {
    wchar_t b[16];
    if (vk >= VK_F1 && vk <= VK_F24) swprintf(b, 16, L"F%d", vk - VK_F1 + 1);
    else swprintf(b, 16, L"0x%02X", vk);
    return b;
}

void ConfigLoad() {
    Config& c = g_cfg;
    Config d;  // defaults
    c.borderless   = ReadBool(L"Display", L"Borderless", d.borderless);
    c.vsync        = ReadInt(L"Display", L"VSync", d.vsync);
    c.fpsLimit     = ReadInt(L"Display", L"FPSLimit", d.fpsLimit);
    c.msaa         = ReadInt(L"Display", L"MSAA", d.msaa);
    c.anisotropy   = ReadInt(L"Display", L"Anisotropy", d.anisotropy);
    c.dpiAware     = ReadBool(L"Display", L"DPIAware", d.dpiAware);
    c.windowTitle  = ReadStr(L"Display", L"WindowTitle", d.windowTitle);
    c.renderDistance = ReadInt(L"Display", L"RenderDistance", d.renderDistance);
    c.gameMaxFps   = ReadInt(L"Display", L"GameMaxFPS", d.gameMaxFps);

    c.menuKey      = ReadKey(L"Overlay", L"MenuKey", d.menuKey);
    c.showFps      = ReadBool(L"Overlay", L"ShowFPS", d.showFps);
    c.fpsCorner    = ReadInt(L"Overlay", L"FPSCorner", d.fpsCorner);
    c.uiScale      = ReadFloat(L"Overlay", L"UIScale", d.uiScale);
    if (c.uiScale < 0.5f || c.uiScale > 4.0f) c.uiScale = 1.0f;
    c.optionsPanel    = ReadBool(L"Overlay", L"PanelInGameOptions", d.optionsPanel);
    c.randomizeButton = ReadBool(L"Overlay", L"RandomizeButton", d.randomizeButton);
    c.randomButtonX   = ReadFloat(L"Overlay", L"RandomButtonX", d.randomButtonX);
    c.randomButtonY   = ReadFloat(L"Overlay", L"RandomButtonY", d.randomButtonY);

    c.screenshotKey = ReadKey(L"Screenshots", L"Key", d.screenshotKey);

    c.backupOnStart     = ReadBool(L"Saves", L"BackupOnStart", d.backupOnStart);
    c.backupIntervalMin = ReadInt(L"Saves", L"BackupIntervalMinutes", d.backupIntervalMin);
    c.backupKeep        = ReadInt(L"Saves", L"KeepBackups", d.backupKeep);

    c.language = ReadStr(L"Language", L"Language", d.language);

    c.controller      = ReadBool(L"Controller", L"Enabled", d.controller);
    c.stickDeadzone   = ReadFloat(L"Controller", L"Deadzone", d.stickDeadzone);
    c.lookSensitivity = ReadFloat(L"Controller", L"LookSensitivity", d.lookSensitivity);
    c.invertLookY     = ReadBool(L"Controller", L"InvertLookY", d.invertLookY);
    c.btnA     = ReadName(L"Controller", L"A", d.btnA);
    c.btnB     = ReadName(L"Controller", L"B", d.btnB);
    c.btnX     = ReadName(L"Controller", L"X", d.btnX);
    c.btnY     = ReadName(L"Controller", L"Y", d.btnY);
    c.btnLB    = ReadName(L"Controller", L"LB", d.btnLB);
    c.btnRB    = ReadName(L"Controller", L"RB", d.btnRB);
    c.btnBack  = ReadName(L"Controller", L"Back", d.btnBack);
    c.btnStart = ReadName(L"Controller", L"Start", d.btnStart);
    c.btnLS    = ReadName(L"Controller", L"LeftStickClick", d.btnLS);
    c.btnRS    = ReadName(L"Controller", L"RightStickClick", d.btnRS);
    c.dpadUp    = ReadName(L"Controller", L"DPadUp", d.dpadUp);
    c.dpadDown  = ReadName(L"Controller", L"DPadDown", d.dpadDown);
    c.dpadLeft  = ReadName(L"Controller", L"DPadLeft", d.dpadLeft);
    c.dpadRight = ReadName(L"Controller", L"DPadRight", d.dpadRight);
    c.trigLeft  = ReadName(L"Controller", L"LeftTrigger", d.trigLeft);
    c.trigRight = ReadName(L"Controller", L"RightTrigger", d.trigRight);

    c.crashDumps = ReadBool(L"Debug", L"CrashDumps", d.crashDumps);
    c.devCommands = ReadBool(L"Debug", L"DevCommands", d.devCommands);

    Log("Config: borderless=%d vsync=%d fpsLimit=%d msaa=%d aniso=%d lang=%s controle=%d",
        c.borderless, c.vsync, c.fpsLimit, c.msaa, c.anisotropy, Narrow(c.language).c_str(), c.controller);
}

// Saves only what the in-game menu can change; the rest of the file is kept as is.
void ConfigSave() {
    const Config& c = g_cfg;
    WriteInt(L"Display", L"Borderless", c.borderless);
    WriteInt(L"Display", L"VSync", c.vsync);
    WriteInt(L"Display", L"FPSLimit", c.fpsLimit);
    WriteInt(L"Display", L"MSAA", c.msaa);
    WriteInt(L"Display", L"Anisotropy", c.anisotropy);
    WriteInt(L"Display", L"RenderDistance", c.renderDistance);
    WriteInt(L"Display", L"GameMaxFPS", c.gameMaxFps);
    WriteStr(L"Overlay", L"MenuKey", KeyName(c.menuKey));
    WriteInt(L"Overlay", L"ShowFPS", c.showFps);
    WriteInt(L"Overlay", L"FPSCorner", c.fpsCorner);
    WriteFloat(L"Overlay", L"UIScale", c.uiScale);
    WriteInt(L"Overlay", L"PanelInGameOptions", c.optionsPanel);
    WriteInt(L"Overlay", L"RandomizeButton", c.randomizeButton);
    WriteInt(L"Saves", L"BackupOnStart", c.backupOnStart);
    WriteInt(L"Saves", L"BackupIntervalMinutes", c.backupIntervalMin);
    WriteInt(L"Saves", L"KeepBackups", c.backupKeep);
    WriteStr(L"Language", L"Language", c.language);
    WriteInt(L"Controller", L"Enabled", c.controller);
    WriteFloat(L"Controller", L"Deadzone", c.stickDeadzone);
    WriteFloat(L"Controller", L"LookSensitivity", c.lookSensitivity);
    WriteInt(L"Controller", L"InvertLookY", c.invertLookY);
    Log("Config salva");
}

} // namespace cwe
