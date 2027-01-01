// Cube World Expanded - loader
struct IDirect3DDevice9;
struct ImFont;
struct ImDrawData;
// Shared declarations used by every module of the loader DLL.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdint>
#include <windows.h>
#include <string>
#include <vector>

#define CWE_VERSION "0.9.0"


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
    int  renderDistance = 0;     // 0 = game's option, else % (10..300), applied while playing
    bool fog = true;
    int  shadows = 1;             // 0 = off, 1 low, 2 medium, 3 high, 4 ultra
    int  soundMaster = 100;       // %, multiplies the ones below
    int  soundKinds[7] = { 100, 100, 100, 100, 100, 100, 100 };  // by SoundKind
    bool softLight = true;        // blue light from the sky, warm sun
    int  fogDistance = 100;      // % of the distance the game uses (25..300)
    bool fastWorld = true;       // faster world generation, same worlds
    int  gameMaxFps = 0;         // 0 = game's option, else options.cfg minTimeStep = 1000/fps

    // [Overlay]
    int  menuKey = VK_F9;
    bool showFps = false;
    int  fpsCorner = 1;          // 0 = top-left, 1 = top-right, 2 = bottom-left, 3 = bottom-right
    float uiScale = 1.0f;
    bool optionsPanel = true;    // our panel opens beside the game's options screen
    bool cubeColors = true;       // cubes added to weapons take the colours of the weapon
    bool titleBackground = true;  // cwe\background.jpg behind the start screens
    bool randomizeButton = true; // "Aleatório" button on the character creation screen
    float randomButtonX = 0.011f, randomButtonY = 0.5f;  // left edge / vertical centre, fraction of the screen

    // [Gameplay] changes to how the game plays/shows things
    bool mobLevel = true;        // creature level next to its name on the life bar
    bool petFoodInfo = true;     // pet food tooltip says which creature it tames
    bool craftQuantity = true;   // quantity selector on the crafting screen (one bar, N items)
    int craftMax = 99;           // highest quantity the selector offers
    int cameraZoom = 50;         // farthest camera distance, x the game's limit (1..50)
    std::string autoRunKey = "Z"; // toggles walking forward by itself (NONE = off)
    bool windowsWhileMoving = true; // inventory/crafting/skills stay open while walking
    bool itemCompare = true;     // green/red stats against the equipped item
    bool stationFilter = true;   // crafting at a station lists only its recipes
    float mobHealth = 1.0f;      // x the monsters' health (0.25..10)
    float mobDamage = 1.0f;      // x the damage monsters do to the player (0..10)
    float lootAmount = 1.0f;     // x the items dropped by monsters (0..10)
    bool campfires = true;       // things built by the player
    std::string contractsKey = "J";
    std::string missionKey = "K"; // journal of missions, prize of a boss
    std::string teamKey = "P";
    bool missionTracker = false; // missions always listed on the screen
    bool huntNight = true;
    int huntNightChance = 30;    // % of the nights
    bool bossAttacks = true;    // announced on the ground
    int bossMinutes = 30;        // between wandering bosses, 0 = none
    int path = 0;                // 0 none, 1 summoner, 2 necromancer
    std::string pathKey = "H";
    std::string strategyKey = "N";
    int lanternRange = 2;        // times the original
    bool freeClasses = true;     // every class can use every item
    bool proficiency = true;     // bonus by kind of item, earned by using it
    float proficiencyBonus = 0.5f;  // % of damage per level (armour: half)
    bool petsDefend = true;      // pets also attack the monsters that hit the player
    int mountEnergy = 1;         // 0 = the game's rule, 1 = refills by itself, 2 = unlimited
    bool freeGlider = true;      // the hang glider goes where the camera points and SPACE accelerates
    float gliderBoost = 2.0f;    // x the cruise speed while accelerating (1..4)
    bool deathMarker = true;     // marks the place of the last death on the map
    bool sellWorse = true;       // window that sells weak equipment in shops
    int sellRarities = 3;        // which rarities go: 1 white, 2 green, 4 blue, 8 purple, 16 yellow
    bool sellKeepBetter = true;  // keeps what does more than the equipped item
    int travelCost = 2;          // fast travel: copper for each 100 blocks (0 = free)
    bool cutaway = true;         // hides the terrain between the camera and the player
    int cutawaySize = 16;        // radius of the hole, % of the screen height (5..50)
    int timeSpeed = 1;           // how many times faster the day goes by (1..100)

    // [Screenshots]
    int  screenshotKey = VK_F12;

    // [Saves]
    bool backupOnStart = true;
    int  backupIntervalMin = 10; // 0 = only on start
    int  backupKeep = 30;

    // [WorldGen]
    bool resourceClusters = true; // chance for bushes/plants/ores to spawn in clusters
    int  clusterChance = 35;      // % chance (0..100) per resource node
    int  clusterMin = 2;          // minimum extra nodes per cluster (1..12)
    int  clusterMax = 4;          // maximum extra nodes per cluster (1..12)
    int  clusterRadius = 6;       // cluster radius in blocks (2..16)
    bool clusterBushes = true;    // bushes, berry bushes, cotton, cobwebscrub, ginseng, cactus
    bool clusterOres = true;      // iron, gold, silver, emerald, sapphire, ruby, diamond, etc.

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
// Replaces the start of a function (whole instructions). Returns a way to call the original one.
void* DetourCode(ULONG_PTR address, const unsigned char* expected, int size, void* hook);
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
void* CreationWidget();             // nullptr until that screen is drawn
void RandomizeCharacter();

// gameplay.cpp
void InstallGameplayHooks();
const std::wstring& LevelLabel();   // translated "LVL " (translate.cpp)
int& CraftQuantity();               // quantity chosen on the crafting screen
int CraftAffordable(void* craftWidget);  // crafts the inventory allows for the recipe on screen; -1 = unknown
int CraftRoom(void* widget);        // how many more fit in the bag, -1 = no limit
static const int kMaxStack = 99;    // of one item in the bag (the game: 50)
bool CraftScreenVisible();          // ui_hooks.cpp: blueprint (crafting) widget drawn this frame
void* CraftWidget();
bool OverlayWantsMouse();
void OverlayEmbeddedDraw();

// movement.cpp
void InstallMovementHooks();
void* GameControllerPtr();          // nullptr until the game has created it
bool PatchCallSite(ULONG_PTR site, ULONG_PTR expectedTarget, void* hook, unsigned char opcode = 0xE8);
bool PlayerDrinking(float* progress);  // eating/drinking an item, 0..1
bool TypingInGame();                // chat or a text field has the keyboard
bool GameTime(int* hour, int* minute);  // false when not in a world of our own
void BedUpdate();                   // lying down opens the window to wait
void WaitUntilHour(float hour);     // fast-forwards the clock; negative cancels
bool Waiting();

// worldmap.cpp
struct Waypoint { int seed; double x, y; int number; int visited; };  // blocks; number 0 = last death
void MapUpdate();                   // once per frame: visited points, last death
int TravelCost(double x, double y);  // copper
int PlayerCoins();
struct City { std::string name; double x, y, radius; };
struct Place { std::string name; double x, y, radius; int type, kind, level, cellX, cellY; };  // type: 1 city, 11, 12, 14 dungeons
std::vector<Place> PlacesAround(double x, double y, int reach);
std::vector<City> VisitedCities();  // cities the player has been to, near the player or the map's centre
bool BeenThere(double x, double y);  // the bright part of the map
bool TravelTo(double x, double y);
void InstallMapHooks();
bool BigMapVisible();
bool MiniMapVisible();
bool MapToScreen(bool big, double x, double y, float* sx, float* sy);
bool ScreenToMap(float sx, float sy, double* x, double* y);
bool PlayerPosition(double* x, double* y);
std::vector<Waypoint> Waypoints();  // of the current world
void AddWaypoint(double x, double y);
void RemoveWaypoint(int number);
void WalkTo(double x, double y);
void StopWalking(const char* why);
void WalkUpdate();                  // once per frame
bool WalkTarget(double* x, double* y);  // false when not walking
bool WalkJump();

// gamestyle.cpp
void GameStyleSetup();
bool GameStyleFont(const char* gameDir, ImFont** big);
void GameStyleFrames();
void GameStyleOutline(ImDrawData* data);

// cutaway.cpp
void InstallCutawayHooks();
void CutawayNewFrame();

// pets.cpp: three more pet slots, at player levels 5, 10 and 20
const int kPetSlots = 3;
struct PetStatus {
    bool unlocked;
    int unlockLevel;
    int state;                      // 0 empty, 1 on its way, 2 following, 3 fainted
    int species, level, xp, nextXp;
    float hp, maxHp;
    char name[20];                  // given by the player
};
void InstallPetHooks();
void* HoveredInventoryItem();       // item (0x118 bytes) under the mouse in the open inventory

// proficiency.cpp
const int kProficiencies = 20;
struct Proficiency { const char* name; int level, xp, next; float bonus; bool defense, inUse; };  // next 0 = highest level
struct SavedProficiency { int level[kProficiencies], xp[kProficiencies]; int size; char magic[8]; };
Proficiency ProficiencyAt(int kind);
int ProficiencyOfItem(const void* item);  // -1 = none
float ProficiencyDamage(void* player);    // multiplier of the damage dealt
float ProficiencyDefense(void* player);   // multiplier of the damage received
void ProficiencyKill(void* player, int xp);
void ProficiencyReset();
void ProficiencySave(SavedProficiency* out);
void ProficiencyLoad(const SavedProficiency* in);
void InstallProficiencyHooks();

void StationRecipes(void* gc, int objectType);  // gameplay.cpp
void CloseCrafting(void* gc);

// campfire.cpp
void BuildUpdate(bool focused);     // choosing the place
bool BuildPlacing();
void BuildTurn(int way);
void BuildCancel();
void BuildDraw();                   // panel beside the crafting window
void CampfireUpdate();              // puts ours back in zones that were loaded again
bool CampfirePrompt(char* text, size_t size);
std::vector<City> Campfires();      // of this world, for the big map

// events.cpp
void InstallEvents();
void EventsBeforeTick(void* world);
void GliderBeforeTick(void* world, int ms);
void InstallGlider();
void ViewUpdate();                 // view.cpp
int ViewBlocks();                  // terrain in sight, in blocks; 0 outside a world
void InstallView();

// bossfight.cpp
void InstallBossFight();
void BossFightDraw();
bool BossDizzy(int64_t id);
void* BossTickEvents();             // movement.cpp: only during the world update
bool ScreenPoint(double x, double y, double z, float* sx, float* sy);  // strategy.cpp
int64_t DungeonBossId();
int64_t WanderingBossId();
void FitBossLife(void* creature);
void BossKilled(int64_t id);
bool BossCreature(int64_t id);      // events.cpp: one of them, also if it has just been killed
int BossExperience(int level, int percent);

// mirror.cpp
const int kMirrorObject = 0x50;     // an object type of our own
bool MirrorReady();
void MirrorUpdate();
bool MirrorNear();

// team.cpp
void OpenTeam();

// bag.cpp
void InstallBag();
void BagDraw();                      // the button that sorts the open tab of the bag
void RefreshInventory();             // pets.cpp

// sound.cpp
enum SoundKind { kSoundCombat, kSoundGroans, kSoundMagic, kSoundVoices, kSoundSteps, kSoundWorld, kSoundItems, kSoundKinds };
void InstallSound();
void SoundSample(int kind);         // -1 = master
int GameSoundVolume();              // the one in the game's own options

// shadows.cpp
void InstallShadows();
void ShadowsNewFrame();
void ShadowsOnReset();
void InstallFastGen();             // fastgen.cpp

// perf.cpp
struct PerfReport {
    float fps, lowFps;              // last minute: average, average of the slowest 1% of the frames
    int hitches;                    // in the last minute
    float part[4], workMs;          // ms per frame: world, waiting for other threads, graphics card, sleeping; all but the sleep
    int memoryMb, memoryMaxMb;      // address space
};
PerfReport GetPerfReport();
void PerfFrame(double ms, bool playing);
void PerfSleep(double ms);
void PerfCard(double ms);
void PerfWorldBegin();
void PerfWorldEnd();
void InstallPerf();
void EventsKill(void* victim, void* kill);
void ContractsRefresh();
bool ContractOffer(int i, std::string* text, int* coins);
bool ContractActive(std::string* text, int* done, int* need, int* coins);
void ContractAccept(int i);
void ContractDrop();
bool HuntNight(int* kills, int* goal);
bool WanderingBoss(std::string* name, int* level, double* x, double* y);
void OpenExpansion();  // overlay.cpp: the F9 panel on that page

int EventsRandom(int n);
void EventsReward(int level, int rarity);          // an item to the bag, world locked

// overlay.cpp: a window of ours in the middle of the screen, with the mouse, until CloseMenu()
void OpenDialog(void (*draw)(), bool aside = false);  // aside: leaves the middle of the screen free

// races.cpp
void InstallRaces();
void GameSeed(unsigned seed);                      // srand of the game's own C runtime
int RaceCount();                                   // 8 when the creation screen could not be changed
bool RacesInCreation();
void SetCreationRace(void* widget, int index, bool sound);
const char* RaceName(int id);
void OpenLook();
void CreationFrame();                              // once per frame

// dungeon.cpp
void DungeonTick(void* player);
void DungeonKill(void* victim, void* kill);
void DungeonReset();
bool DungeonKey();
bool DungeonVisible();
bool DungeonLine(char* text, size_t size, bool* urgent);
bool DungeonBoss(double* x, double* y);
int DungeonRecord();                // how many were beaten
bool DungeonBeaten(double x, double y);
bool DungeonFighting();             // inside one that is not over
void DungeonFrame();

// quests.cpp
const int kBoardObject = 0x15;                     // a market stand
void QuestTick(void* player);
void QuestKill(void* victim);
void QuestDungeon(const Place& p);
void QuestReset();
void OpenBoard();
void OpenJournal();
int QuestCount();
bool QuestLine(int i, char* text, size_t size, bool* ready);
bool QuestPlace(int i, double* x, double* y, bool cities);  // cities: also where to go back to
bool QuestBoard(double* x, double* y, double* z = nullptr);
bool QuestAtBoard();
float QuestTravelDiscount(double x, double y);
bool WorldObject(int type, const float* size, const int64_t* pos, int turn);  // campfire.cpp: puts it there if it is missing

// allies.cpp: travellers met in the world
bool TravelerTalk(void* creature);                 // false = not one of them

// pets.cpp, for allies.cpp
void* CreateFollower(void* world, void* player, void (*prepare)(void* creature, void* data), void* data, int64_t* outId);
void DismissFollower(void* world, int64_t id);
int64_t PetSlotCreature(int slot);

// allies.cpp
enum { kMercenaries = 4 };
void InstallAllies();
void AlliesBeforeTick(void* world);
void AlliesKill(void* victim);
bool AllyId(int64_t id);
float AllyAttack();
float AllyDefense();
bool HasOrder(int64_t id);
void ClearOrder(int64_t id);
void GiveOrder(int64_t id, double x, double y, double z, int64_t target);  // target 0 = go there and hold
void* __cdecl AiOwner(void* creature, void* owner);
bool SolidBlock(int x, int y, int z);                 // world locked
double GroundAt(double x, double y, double z);        // world locked
bool RockAbove(double x, double y, double z);         // world locked
bool RaisedId(int64_t id);
struct RaisedOne { double x, y, z; float size, tall; int seconds; };
int RaisedList(RaisedOne* out, int room);
void PathPower();
bool PathStatus(int* count, int* most, int* cooldown);
int MostSpirits();
int MostRaised();
int MercenaryPrice(bool company);   // company: takes the traveller away from a group
const char* MercenaryJob(int job);
const char* MercenaryName(int i);    // "" = hired from the menu
bool MercenaryAt(int i, int* job, float* life, float* maxLife, int* seconds);
void DismissMercenary(int i);

// abilities.cpp
void InstallAbilities();
int AbilityCount();
bool AbilityLearned(int i);
std::string AbilityName(int i);
int AbilityOnKey(int key);             // index, -1 = the class's own
void SetAbilityOnKey(int key, int i);

// strategy.cpp
void InputMenuToggled(bool open);  // dinput_hooks.cpp: hands the mouse over
bool StrategyOn();
bool StrategyUnderRock();            // cave or dungeon over what its camera looks at
bool StrategyFocus(double* at);     // where its camera looks; false when off
void StrategyToggle();
void StrategyUpdate(bool focused);
void StrategyDraw();
void RaisedDraw();
void InstallStrategy();

// background.cpp
void InstallBackground();

// trainer.cpp
bool BenchVisible();                // customizing a weapon
void BenchDraw();
std::string ItemLabel(const unsigned char* item);  // name in the game, UTF-8
void InstallCubes();               // cubes.cpp
void InstallTrainer();
void SelectorKeys(unsigned char* keys);  // movement.cpp: potions while walking
void TrainerUpdate();
void TrainerDraw();
bool TrainerVisible();
void CloseMenu();                  // overlay.cpp: closes the F9 panel
bool CameraFocal(float* xy);  // cutaway.cpp: scale of the projection of the last frame

// modsui.cpp
void ModsUpdate(bool focused);
void InstallPrompts();
void InteractKey(unsigned char* keys);  // R on something of ours; from the keyboard of the game
bool ModsVisible();
void ModsDraw();
bool ModsTab();  // page "Expansão" of the F9 panel; true when a setting changed
void PetsBeforeTick(void* world);   // game thread, before each world update
PetStatus PetSlot(int slot);
float PetSkill(int64_t id);        // bonus of the Pet Master skill, 1 if it is not a pet of the player
bool MainPetPresent();
bool HoldingPet();                  // the mouse carries a pet item
void PetSlotClick(int slot);        // put / take / exchange with the held item
void PetSlotReturn(int slot);       // back to the inventory
void PetMainReturn();               // the main pet too
bool HoveringPet();                 // mouse on a pet of the inventory
bool EquipHoveredPet();             // to the first free slot; false if the mouse is not on a pet
bool PetSlotCentre(int slot, float* x, float* y);  // overlay.cpp; false with the inventory closed
std::string SpeciesName(int species);

// difficulty.cpp
void InstallDifficultyHooks();
void MountUpdate();                 // once per frame

// gameplay.cpp: selling what is worse than the equipped items
bool ShopOpen();
bool InventoryOpen();
int PlayerPower();
struct SaleItem {                   // equipment in the bag below the player's power
    std::string key, name;
    char* page;
    int index, units, price, power, rarity;
    int gain;                       // % over the equipped one, -1000 = nothing equipped to compare
    bool custom;                    // has cubes put by the player
    bool empty;                     // nothing is equipped in its slot
    bool byRule, marked, sell;      // what the filters say, changed by hand, result
};
std::vector<SaleItem> SaleList();
void SaleMark(const SaleItem& item);  // sell <-> keep
void SellMarked();
int SoldItems();                    // units that UndoSell can bring back
bool UndoSell();

// worldgen.cpp
void InstallWorldGenHooks();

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
bool AutoRunActive();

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
    volatile long clusteredZones = 0;
    volatile long clusteredResources = 0;
    char lastBackup[64] = "";
    char lastScreenshot[260] = "";
};
Stats& GetStats();

std::string Narrow(const std::wstring& w);
std::wstring Widen(const std::string& s);

} // namespace cwe
