// Cube World Expanded - cwe.ini (next to Cube.exe)
#include "common.h"
#include <cstdio>
#include <cwchar>

namespace cwe {

static const wchar_t* const kSoundKeys[7] = { L"Combat", L"Groans", L"Magic", L"Voices", L"Steps", L"World", L"Items" };
static int Percent(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }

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
static float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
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
    if (c.renderDistance != 0) c.renderDistance = c.renderDistance < 10 ? 10 : c.renderDistance > 300 ? 300 : c.renderDistance;
    c.fastWorld = ReadBool(L"Display", L"FastWorld", d.fastWorld);
    c.fog = ReadBool(L"Display", L"Fog", d.fog);
    c.fogDistance = ReadInt(L"Display", L"FogDistance", d.fogDistance);
    c.shadows = ReadInt(L"Display", L"Shadows", d.shadows);
    c.shadows = c.shadows < 0 ? 0 : c.shadows > 4 ? 4 : c.shadows;
    c.soundMaster = Percent(ReadInt(L"Sound", L"Master", d.soundMaster));
    for (int i = 0; i < 7; ++i) c.soundKinds[i] = Percent(ReadInt(L"Sound", kSoundKeys[i], d.soundKinds[i]));
    c.soundKinds[kSoundGroans] = Percent(ReadInt(L"Sound", L"Groans", c.soundKinds[kSoundCombat]));  // new in 0.7.1: starts equal to the blows
    c.softLight = ReadBool(L"Display", L"SoftLight", d.softLight);
    c.fogDistance = c.fogDistance < 25 ? 25 : c.fogDistance > 300 ? 300 : c.fogDistance;
    c.gameMaxFps   = ReadInt(L"Display", L"GameMaxFPS", d.gameMaxFps);

    c.menuKey      = ReadKey(L"Overlay", L"MenuKey", d.menuKey);
    c.showFps      = ReadBool(L"Overlay", L"ShowFPS", d.showFps);
    c.fpsCorner    = ReadInt(L"Overlay", L"FPSCorner", d.fpsCorner);
    c.uiScale      = ReadFloat(L"Overlay", L"UIScale", d.uiScale);
    if (c.uiScale < 0.5f || c.uiScale > 4.0f) c.uiScale = 1.0f;
    c.optionsPanel    = ReadBool(L"Overlay", L"PanelInGameOptions", d.optionsPanel);
    c.cubeColors = ReadBool(L"Gameplay", L"CubeColors", d.cubeColors);
    c.titleBackground = ReadBool(L"Overlay", L"TitleBackground", d.titleBackground);
    c.randomizeButton = ReadBool(L"Overlay", L"RandomizeButton", d.randomizeButton);
    c.randomButtonX   = ReadFloat(L"Overlay", L"RandomButtonX", d.randomButtonX);
    c.randomButtonY   = ReadFloat(L"Overlay", L"RandomButtonY", d.randomButtonY);
    c.mobLevel        = ReadBool(L"Gameplay", L"MobLevel", d.mobLevel);
    c.petFoodInfo     = ReadBool(L"Gameplay", L"PetFoodInfo", d.petFoodInfo);
    c.craftQuantity   = ReadBool(L"Gameplay", L"CraftQuantity", d.craftQuantity);
    c.craftMax        = ReadInt(L"Gameplay", L"CraftMax", d.craftMax);
    c.cameraZoom      = ReadInt(L"Gameplay", L"CameraZoom", d.cameraZoom);
    if (c.cameraZoom < 1) c.cameraZoom = 1;
    if (c.cameraZoom > 50) c.cameraZoom = 50;
    c.autoRunKey      = ReadName(L"Gameplay", L"AutoRunKey", d.autoRunKey);
    c.windowsWhileMoving = ReadBool(L"Gameplay", L"WindowsWhileMoving", d.windowsWhileMoving);
    c.itemCompare     = ReadBool(L"Gameplay", L"ItemCompare", d.itemCompare);
    c.stationFilter   = ReadBool(L"Gameplay", L"StationFilter", d.stationFilter);
    c.mobHealth       = Clamp(ReadFloat(L"Gameplay", L"MonsterHealth", d.mobHealth), 0.25f, 10.0f);
    c.mobDamage       = Clamp(ReadFloat(L"Gameplay", L"MonsterDamage", d.mobDamage), 0.0f, 10.0f);
    c.lootAmount      = Clamp(ReadFloat(L"Gameplay", L"LootAmount", d.lootAmount), 0.0f, 10.0f);
    c.campfires       = ReadBool(L"Gameplay", L"Campfires", d.campfires);
    c.contractsKey    = ReadName(L"Gameplay", L"ContractsKey", d.contractsKey);
    c.missionKey      = ReadName(L"Gameplay", L"MissionKey", d.missionKey);
    c.teamKey         = ReadName(L"Gameplay", L"TeamKey", d.teamKey);
    c.missionTracker  = ReadBool(L"Gameplay", L"MissionTracker", d.missionTracker);
    c.huntNight       = ReadBool(L"Gameplay", L"HuntNight", d.huntNight);
    c.huntNightChance = ReadInt(L"Gameplay", L"HuntNightChance", d.huntNightChance);
    c.bossAttacks     = ReadBool(L"Gameplay", L"BossAttacks", d.bossAttacks);
    c.bossMinutes     = ReadInt(L"Gameplay", L"BossMinutes", d.bossMinutes);
    c.path            = ReadInt(L"Gameplay", L"Path", d.path);
    c.pathKey         = ReadName(L"Gameplay", L"PathKey", d.pathKey);
    c.strategyKey     = ReadName(L"Gameplay", L"StrategyKey", d.strategyKey);
    c.lanternRange    = ReadInt(L"Gameplay", L"LanternRange", d.lanternRange);
    c.freeClasses     = ReadBool(L"Gameplay", L"FreeClasses", d.freeClasses);
    c.proficiency     = ReadBool(L"Gameplay", L"Proficiency", d.proficiency);
    c.proficiencyBonus = ReadFloat(L"Gameplay", L"ProficiencyBonus", d.proficiencyBonus);
    c.petsDefend      = ReadBool(L"Gameplay", L"PetsDefend", d.petsDefend);
    c.mountEnergy     = ReadInt(L"Gameplay", L"MountEnergy", d.mountEnergy);
    c.freeGlider      = ReadBool(L"Gameplay", L"FreeGlider", d.freeGlider);
    c.gliderBoost     = ReadFloat(L"Gameplay", L"GliderBoost", d.gliderBoost);
    if (!(c.gliderBoost >= 1.0f)) c.gliderBoost = 1.0f;
    if (c.gliderBoost > 4.0f) c.gliderBoost = 4.0f;
    c.deathMarker     = ReadBool(L"Gameplay", L"DeathMarker", d.deathMarker);
    c.sellWorse       = ReadBool(L"Gameplay", L"SellWorseButton", d.sellWorse);
    c.sellRarities    = ReadInt(L"Gameplay", L"SellRarities", d.sellRarities) & 31;
    c.sellKeepBetter  = ReadBool(L"Gameplay", L"SellKeepBetter", d.sellKeepBetter);
    c.travelCost      = ReadInt(L"Gameplay", L"FastTravelCost", d.travelCost);
    if (c.travelCost < 0) c.travelCost = 0;
    c.cutaway         = ReadBool(L"Gameplay", L"SeeThroughWalls", d.cutaway);
    c.cutawaySize     = ReadInt(L"Gameplay", L"SeeThroughSize", d.cutawaySize);
    if (c.cutawaySize < 5) c.cutawaySize = 5;
    if (c.cutawaySize > 50) c.cutawaySize = 50;
    c.timeSpeed       = ReadInt(L"Gameplay", L"TimeSpeed", d.timeSpeed);
    if (c.timeSpeed < 1) c.timeSpeed = 1;
    if (c.timeSpeed > 100) c.timeSpeed = 100;

    c.screenshotKey = ReadKey(L"Screenshots", L"Key", d.screenshotKey);

    c.backupOnStart     = ReadBool(L"Saves", L"BackupOnStart", d.backupOnStart);
    c.backupIntervalMin = ReadInt(L"Saves", L"BackupIntervalMinutes", d.backupIntervalMin);
    c.backupKeep        = ReadInt(L"Saves", L"KeepBackups", d.backupKeep);

    c.resourceClusters  = ReadBool(L"WorldGen", L"ResourceClusters", d.resourceClusters);
    c.clusterChance     = ReadInt(L"WorldGen", L"ClusterChance", d.clusterChance);
    if (c.clusterChance < 0) c.clusterChance = 0;
    if (c.clusterChance > 100) c.clusterChance = 100;
    c.clusterMin        = ReadInt(L"WorldGen", L"ClusterMin", d.clusterMin);
    if (c.clusterMin < 1) c.clusterMin = 1;
    if (c.clusterMin > 12) c.clusterMin = 12;
    c.clusterMax        = ReadInt(L"WorldGen", L"ClusterMax", d.clusterMax);
    if (c.clusterMax < c.clusterMin) c.clusterMax = c.clusterMin;
    if (c.clusterMax > 12) c.clusterMax = 12;
    c.clusterRadius     = ReadInt(L"WorldGen", L"ClusterRadius", d.clusterRadius);
    if (c.clusterRadius < 2) c.clusterRadius = 2;
    if (c.clusterRadius > 16) c.clusterRadius = 16;
    c.clusterBushes     = ReadBool(L"WorldGen", L"ClusterBushes", d.clusterBushes);
    c.clusterOres       = ReadBool(L"WorldGen", L"ClusterOres", d.clusterOres);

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
    WriteInt(L"Display", L"Fog", c.fog);
    WriteInt(L"Display", L"FogDistance", c.fogDistance);
    WriteInt(L"Display", L"Shadows", c.shadows);
    WriteInt(L"Display", L"SoftLight", c.softLight);
    WriteInt(L"Sound", L"Master", c.soundMaster);
    for (int i = 0; i < 7; ++i) WriteInt(L"Sound", kSoundKeys[i], c.soundKinds[i]);
    WriteInt(L"Display", L"FastWorld", c.fastWorld ? 1 : 0);
    WriteInt(L"Display", L"GameMaxFPS", c.gameMaxFps);
    WriteStr(L"Overlay", L"MenuKey", KeyName(c.menuKey));
    WriteInt(L"Overlay", L"ShowFPS", c.showFps);
    WriteInt(L"Overlay", L"FPSCorner", c.fpsCorner);
    WriteFloat(L"Overlay", L"UIScale", c.uiScale);
    WriteInt(L"Overlay", L"PanelInGameOptions", c.optionsPanel);
    WriteInt(L"Gameplay", L"CubeColors", c.cubeColors);
    WriteInt(L"Overlay", L"TitleBackground", c.titleBackground);
    WriteInt(L"Overlay", L"RandomizeButton", c.randomizeButton);
    WriteInt(L"Gameplay", L"MobLevel", c.mobLevel);
    WriteInt(L"Gameplay", L"PetFoodInfo", c.petFoodInfo);
    WriteInt(L"Gameplay", L"CraftQuantity", c.craftQuantity);
    WriteInt(L"Gameplay", L"CraftMax", c.craftMax);
    WriteInt(L"Gameplay", L"CameraZoom", c.cameraZoom);
    WriteInt(L"Gameplay", L"WindowsWhileMoving", c.windowsWhileMoving);
    WriteInt(L"Gameplay", L"ItemCompare", c.itemCompare);
    WriteInt(L"Gameplay", L"StationFilter", c.stationFilter);
    WriteFloat(L"Gameplay", L"MonsterHealth", c.mobHealth);
    WriteFloat(L"Gameplay", L"MonsterDamage", c.mobDamage);
    WriteFloat(L"Gameplay", L"LootAmount", c.lootAmount);
    WriteInt(L"Gameplay", L"Campfires", c.campfires);
    WriteInt(L"Gameplay", L"MissionTracker", c.missionTracker);
    WriteInt(L"Gameplay", L"HuntNight", c.huntNight);
    WriteInt(L"Gameplay", L"HuntNightChance", c.huntNightChance);
    WriteInt(L"Gameplay", L"BossMinutes", c.bossMinutes);
    WriteInt(L"Gameplay", L"BossAttacks", c.bossAttacks);
    WriteInt(L"Gameplay", L"Path", c.path);
    WriteInt(L"Gameplay", L"LanternRange", c.lanternRange);
    WriteInt(L"Gameplay", L"FreeClasses", c.freeClasses);
    WriteInt(L"Gameplay", L"Proficiency", c.proficiency);
    WriteFloat(L"Gameplay", L"ProficiencyBonus", c.proficiencyBonus);
    WriteInt(L"Gameplay", L"PetsDefend", c.petsDefend);
    WriteInt(L"Gameplay", L"MountEnergy", c.mountEnergy);
    WriteInt(L"Gameplay", L"FreeGlider", c.freeGlider);
    WriteFloat(L"Gameplay", L"GliderBoost", c.gliderBoost);
    WriteInt(L"Gameplay", L"DeathMarker", c.deathMarker);
    WriteInt(L"Gameplay", L"SellWorseButton", c.sellWorse);
    WriteInt(L"Gameplay", L"SellRarities", c.sellRarities);
    WriteInt(L"Gameplay", L"SellKeepBetter", c.sellKeepBetter);
    WriteInt(L"Gameplay", L"FastTravelCost", c.travelCost);
    WriteInt(L"Gameplay", L"SeeThroughWalls", c.cutaway);
    WriteInt(L"Gameplay", L"SeeThroughSize", c.cutawaySize);
    WriteInt(L"Gameplay", L"TimeSpeed", c.timeSpeed);
    WriteInt(L"Saves", L"BackupOnStart", c.backupOnStart);
    WriteInt(L"Saves", L"BackupIntervalMinutes", c.backupIntervalMin);
    WriteInt(L"Saves", L"KeepBackups", c.backupKeep);
    WriteInt(L"WorldGen", L"ResourceClusters", c.resourceClusters);
    WriteInt(L"WorldGen", L"ClusterChance", c.clusterChance);
    WriteInt(L"WorldGen", L"ClusterMin", c.clusterMin);
    WriteInt(L"WorldGen", L"ClusterMax", c.clusterMax);
    WriteInt(L"WorldGen", L"ClusterRadius", c.clusterRadius);
    WriteInt(L"WorldGen", L"ClusterBushes", c.clusterBushes);
    WriteInt(L"WorldGen", L"ClusterOres", c.clusterOres);
    WriteStr(L"Language", L"Language", c.language);
    WriteInt(L"Controller", L"Enabled", c.controller);
    WriteFloat(L"Controller", L"Deadzone", c.stickDeadzone);
    WriteFloat(L"Controller", L"LookSensitivity", c.lookSensitivity);
    WriteInt(L"Controller", L"InvertLookY", c.invertLookY);
    Log("Config salva");
}

} // namespace cwe
