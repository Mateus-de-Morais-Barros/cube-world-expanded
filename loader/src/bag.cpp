// Cube World Expanded - the bag: a button that sorts the open tab, and a fair price to adapt items
//
// Bag: creature+0x11DC is a vector of tabs, each a vector of 0x11C byte slots {count, item}. Empty
// slots have count 0. The window (gc+0x800954) shows the tab in +0x1B4. Items are plain data.
//
// Adapting (the tower of the city): 0x40F4F0(window) is the price in platinum coins, worked out
// again in 0x410B9B to be shown. The game asks 2 * 2^((level + rarity - 1) / 4) for each level, so
// it doubles every four levels, while a boss or a mission gives at most 51 coins. 0x40F570 refuses
// an item adapted before (item+0x0E, bit 1): an item could follow the player only once.
#include "gameapi.h"
#include "gameui.h"
#include "imgui.h"
#include <algorithm>
#include <vector>

namespace cwe {
using namespace game;

// ---------------------------------------------------------------- sorting
static const int kSlot = 0x11C;
struct Slot { int count; unsigned char item[0x118]; };
static_assert(sizeof(Slot) == kSlot, "slot size");

static int Level(const Slot& s) { return *(const short*)(s.item + 0x10); }
static bool Before(const Slot& a, const Slot& b) {
    if (a.item[0] != b.item[0]) return a.item[0] < b.item[0];                  // weapons, chest, gloves...
    const bool gear = a.item[0] >= 3 && a.item[0] <= 9;
    if (gear) {                                                                // the best ones first
        if (Level(a) != Level(b)) return Level(a) > Level(b);
        if (a.item[0x0C] != b.item[0x0C]) return a.item[0x0C] > b.item[0x0C];  // rarity
    }
    if (a.item[1] != b.item[1]) return a.item[1] < b.item[1];
    if (a.item[0x0D] != b.item[0x0D]) return a.item[0x0D] < b.item[0x0D];      // material
    if (Level(a) != Level(b)) return Level(a) > Level(b);
    if (a.item[0x0C] != b.item[0x0C]) return a.item[0x0C] > b.item[0x0C];
    return a.count > b.count;
}

static int OpenTab() {
    void* window = Gc() ? Field<void*>(Gc(), 0x800954) : nullptr;
    return window ? Field<int>(window, 0x1B4) : -1;
}

static void SortTab() {
    int tab = OpenTab();
    {
        Lock lock;
        char** pages = &Field<char*>(Player(), kPages);
        if (!pages[0] || tab < 0 || tab >= (int)((pages[1] - pages[0]) / 12)) return;
        auto page = (char**)(pages[0] + tab * 12);
        int count = (int)((page[1] - page[0]) / kSlot);
        if (count < 2) return;
        std::vector<Slot> all((size_t)count), full;
        memcpy(all.data(), page[0], (size_t)count * kSlot);
        for (auto& s : all) if (s.count > 0) full.push_back(s);
        std::stable_sort(full.begin(), full.end(), Before);
        memset(page[0], 0, (size_t)count * kSlot);
        for (size_t i = 0; i < full.size(); ++i) memcpy(page[0] + i * kSlot, &full[i], kSlot);
        for (size_t i = full.size(), e = 0; i < (size_t)count; ++i) {          // the empty ones as they were, at the end
            while (e < all.size() && all[e].count > 0) ++e;
            if (e < all.size()) memcpy(page[0] + i * kSlot, &all[e++], kSlot);
        }
    }
    RefreshInventory();
    Sound();
}

// A small button in the style of the bag. True when clicked.
static bool BagButton(const char* id, ImVec2 a, const char* text, const char* tip) {
    const ImVec2 size(112, 36);
    bool clicked = false;
    ImGui::SetNextWindowPos(a);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool open = ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove);
    ImGui::PopStyleVar();
    if (open) {
        clicked = ImGui::InvisibleButton("button", size);
        bool over = ImGui::IsItemHovered();
        auto dl = ImGui::GetWindowDrawList();
        ImVec2 b(a.x + size.x, a.y + size.y);
        ui::Frame(dl, ImVec2(a.x + 2, a.y + 2), ImVec2(b.x - 2, b.y - 2), 3, ui::kWhite, over ? IM_COL32(140, 140, 140, 190) : ui::kBack);
        ImVec2 t = ImGui::CalcTextSize(text);
        dl->AddText(ImVec2((float)(int)((a.x + b.x - t.x) * 0.5f), (float)(int)((a.y + b.y - t.y) * 0.5f)), ui::kWhite, text);
        if (over && ui::BeginTip()) { ImGui::TextUnformatted(tip); ui::EndTip(); }
    }
    ImGui::End();
    return clicked;
}

void BagDraw() {  // at the right of the tabs of the bag, and after the pet slots
    if (!InventoryOpen()) return;
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    if (BagButton("##cwebag", ImVec2((float)((int)screen.x / 2) + 199 - 112, (float)((int)screen.y / 2) - 325), "Organizar", "Organiza só esta aba: por tipo, do melhor para o pior")) SortTab();
    float x, y;
    if (PetSlotCentre(kPetSlots - 1, &x, &y) && BagButton("##cweteam", ImVec2((float)(int)(x + 34), (float)(int)(y - 18)), "Equipe", "Todos os pets e contratados, com a opção de dispensar")) OpenTeam();
}

// ---------------------------------------------------------------- adapting
// So many platinum coins for each level, by rarity, up to 15 levels; never more than the game's price.
static int __cdecl AdaptPrice(const unsigned char* item) {
    if (!item || !Player()) return 0;
    int from = *(const short*)(item + 0x10), levels = Field<int>(Player(), kLevel) - from, rarity = item[0x0C];
    if (levels <= 0) return 0;  // down to the player's level: free
    double original = levels * 2.0 * pow(2.0, 0.25 * (from + rarity - 1));
    int fair = (levels > 15 ? 15 : levels) * (2 + 2 * (rarity > 5 ? 5 : rarity));
    return original < fair ? (int)original : fair;
}
typedef const unsigned char*(__thiscall * AdaptItem_t)(void* window);
static int __fastcall Hook_AdaptPrice(void* window, void* /*edx*/) { return AdaptPrice(((AdaptItem_t)Addr(0x40F570))(window)); }

static bool Patch(ULONG_PTR address, const unsigned char* expected, const unsigned char* bytes, int size) {
    auto code = (unsigned char*)Addr(address);
    DWORD old;
    if (memcmp(code, expected, (size_t)size) != 0 || !VirtualProtect(code, (size_t)size, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(code, bytes, (size_t)size);
    VirtualProtect(code, (size_t)size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, (size_t)size);
    return true;
}

void InstallBag() {
    static const unsigned char start[] = { 0x56, 0x8B, 0xF1, 0xE8 };  // push esi; mov esi, ecx; call: the jump covers part of the call
    bool price = false, shown = false, again = false;
    // The whole function is replaced, so nothing of it needs to run again.
    unsigned char jump[5] = { 0xE9 }, was[5];
    memcpy(was, (void*)Addr(0x40F4F0), 5);
    *(int*)(jump + 1) = (int)((ULONG_PTR)Hook_AdaptPrice - (Addr(0x40F4F0) + 5));
    if (memcmp(was, start, 4) == 0) price = Patch(0x40F4F0, was, jump, 5);
    // The number on the window. ecx = item: push ecx; call; add esp, 4; mov edi, eax; jmp 0x410C14
    static const unsigned char old[] = { 0x8B, 0x83, 0x6C, 0x01, 0x00, 0x00, 0x0F, 0xBF, 0x71, 0x10, 0x8B, 0x80, 0xD0, 0x06 };
    unsigned char code[14] = { 0x51, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04, 0x8B, 0xF8, 0xEB, 0, 0x90 };
    *(int*)(code + 2) = (int)((ULONG_PTR)AdaptPrice - (Addr(0x410B9B) + 6));
    code[12] = (unsigned char)(0x410C14 - (0x410B9B + 13));
    if (price) shown = Patch(0x410B9B, old, code, 14);
    static const unsigned char refuse[] = { 0x0F, 0x45, 0xD0 }, accept[] = { 0x90, 0x90, 0x90 };  // cmovne edx, eax
    again = Patch(0x40F638, refuse, accept, 3);
    Log("Adaptar itens: preco=%s mostrado=%s de novo=%s", price ? "ok" : "FALHOU", shown ? "ok" : "FALHOU", again ? "ok" : "FALHOU");
}

} // namespace cwe
