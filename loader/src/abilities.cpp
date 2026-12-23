// Cube World Expanded - abilities of any class on the keys 1 to 4
//
// Every frame (0x48B8BB) the game fills a list of ability ids, gc+0x800814: [0] and [1] are the
// mouse buttons, by weapon, and [2], [3], [4] the three abilities of the class, by class. Those
// not learned are set to 0 (levels at creature+0x1150, one per tier, the same for all classes).
// From there on everything (icons, waiting time, mana, casting) goes by id, whatever the class,
// so putting other ids in the list is enough. We do it at 0x48BD9E, once the list is ready.
#include "gameapi.h"

namespace cwe {
using namespace game;

struct Known { int id; const char *name, *job; };
static const Known kKnown[] = {
    { 0x36, "Esmagar", "Guerreiro" }, { 0x15, "Chute", "Arqueiro" }, { 0x22, "Corrente de cura", "Mago" }, { 0x58, "Explosão de fogo", "Mago" },
    { 0x30, "Interceptar", "Ladino" },
    { 0x56, "Ciclone", "Guerreiro" }, { 0x32, "Recuo", "Arqueiro" }, { 0x67, "Escudo de mana", "Mago" }, { 0x4F, "Espreitar", "Ladino" },
    { 0x66, "Frenesi de guerra", "Guerreiro" }, { 0x65, "Baluarte", "Guerreiro" }, { 0x64, "Agilidade", "Arqueiro" }, { 0x63, "Mirar", "Arqueiro" },
    { 0x31, "Teletransporte", "Mago" }, { 0x60, "Shuriken", "Ladino" }, { 0x61, "Camuflagem", "Ladino" },
};
static const int kCount = (int)(sizeof(kKnown) / sizeof(kKnown[0]));
static int g_keys[4] = {};  // ability id, 0 = the class's own
static char g_name[17] = "";
static bool g_ok = false;

int AbilityCount() { return kCount; }
int AbilityTier(int i) { return i < 5 ? 0 : i < 9 ? 1 : 2; }
static int TierOf(int id) {
    for (int i = 0; i < kCount; ++i) if (kKnown[i].id == id) return AbilityTier(i);
    return -1;
}
bool AbilityLearned(int i) { return Player() && Field<int>(Player(), 0x1150 + AbilityTier(i) * 4) > 0; }

std::string AbilityName(int i) { return std::string(kKnown[i].name) + " (" + kKnown[i].job + ")"; }

// ---------------------------------------------------------------- by character
static std::wstring FilePath() { return CweDir() + L"abilities.txt"; }
static void Load() {
    memset(g_keys, 0, sizeof(g_keys));
    FILE* f = _wfopen(FilePath().c_str(), L"r");
    if (!f) return;
    char line[160];
    std::string mine = std::string(g_name) + "|";
    while (fgets(line, sizeof(line), f))
        if (strncmp(line, mine.c_str(), mine.size()) == 0) sscanf(line + mine.size(), "%d %d %d %d", &g_keys[0], &g_keys[1], &g_keys[2], &g_keys[3]);
    fclose(f);
    for (int& id : g_keys) if (TierOf(id) < 0) id = 0;
}
static void Save() {
    std::vector<std::string> others;
    char line[160];
    std::string mine = std::string(g_name) + "|";
    if (FILE* f = _wfopen(FilePath().c_str(), L"r")) {
        while (fgets(line, sizeof(line), f)) if (strncmp(line, mine.c_str(), mine.size()) != 0) others.push_back(line);
        fclose(f);
    }
    FILE* f = _wfopen(FilePath().c_str(), L"w");
    if (!f) return;
    for (auto& s : others) fputs(s.c_str(), f);
    fprintf(f, "%s%d %d %d %d\n", mine.c_str(), g_keys[0], g_keys[1], g_keys[2], g_keys[3]);
    fclose(f);
}
int AbilityOnKey(int key) {  // index, -1 = the class's own
    for (int i = 0; i < kCount; ++i) if (kKnown[i].id == g_keys[key]) return i;
    return -1;
}
void SetAbilityOnKey(int key, int i) {
    g_keys[key] = i < 0 ? 0 : kKnown[i].id;
    Save();
}

// ---------------------------------------------------------------- the list of the game
typedef int(__thiscall * Size_t)(void* list);
typedef void(__thiscall * Push_t)(void* list, const int* value);
static int __fastcall Hook_ListReady(void* other, void* /*edx*/) {  // counts another list of the controller
    void* gc = Gc();
    void* player = Player();
    if (gc && player) {
        if (strncmp(g_name, &Field<char>(player, 0x1168), 16) != 0) {
            memcpy(g_name, &Field<char>(player, 0x1168), 16);
            Load();
        }
        void* list = (char*)gc + 0x800814;
        for (int k = 0; k < 4; ++k) {
            int id = g_keys[k];
            if (!id || Field<int>(player, 0x1150 + TierOf(id) * 4) <= 0) continue;
            static const int none = 0;
            while (((Size_t)Addr(0x487F50))(list) < k + 3) ((Push_t)Addr(0x66ADD0))(list, &none);
            Field<int*>(list, 0)[k + 2] = id;
        }
    }
    return ((Size_t)Addr(0x487F50))(other);
}

void InstallAbilities() {
    g_ok = PatchCallSite(0x48BD9E, 0x487F50, (void*)Hook_ListReady);
    Log("Habilidades: teclas=%s", g_ok ? "ok" : "FALHOU");
}

} // namespace cwe
