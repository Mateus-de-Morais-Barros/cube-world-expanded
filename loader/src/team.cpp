// Cube World Expanded - the team: everybody who follows the player, in one window
//
// The main pet (the item at player+0x1020), the extra pets (pets.cpp) and the hired ones
// (allies.cpp). From here a pet goes back to the bag and a hired one is dismissed.
#include "gameapi.h"
#include "gameui.h"
#include "imgui.h"

namespace cwe {
using namespace game;

static int g_asking = -1;  // hired one waiting for the second click

static void Life(float life, float most) {
    ImVec2 a = ImGui::GetCursorScreenPos(), size(ui::Px(230), ui::Px(20));
    char text[32];
    snprintf(text, sizeof(text), "%.0f/%.0f", life, most);
    ui::Bar(ImGui::GetWindowDrawList(), a, ImVec2(a.x + size.x, a.y + size.y), most > 0 ? life / most : 0, IM_COL32(255, 70, 70, 255), IM_COL32(190, 20, 20, 255), text);
    ImGui::Dummy(size);
}

static void TeamDialog() {
    if (!InWorld()) { CloseMenu(); return; }
    void* player = Player();
    int pets = 0, hired = 0, slot = -1, dismiss = -1;
    bool main = false;
    ui::Text(ui::kCyan, "Sua equipe");
    ui::Heading("Pets");
    unsigned char* item = &Field<unsigned char>(player, 0x1020);
    if (item[0]) {
        ++pets;
        void* pet = Find(Field<int64_t>(player, kMainPet));
        char name[20] = "";
        int n = *(int*)(item + 0x114);
        for (int i = 0; i < n && i < 16; ++i) name[i] = (char)item[0x17 + i * 8];
        ui::Text(ui::kWhite, "%s nv %d, mascote principal", name[0] ? name : SpeciesName(item[1]).c_str(), pet ? Field<int>(pet, kLevel) : (int)*(short*)(item + 0x10));
        if (pet && Field<float>(pet, kLife) > 0) { Life(Field<float>(pet, kLife), MaxLife(pet)); ImGui::SameLine(); }
        else ui::Text(ui::kRed, "Desmaiado");
        ImGui::PushID("main");
        if (ui::Button("Guardar")) main = true;
        ImGui::PopID();
    }
    for (int i = 0; i < kPetSlots; ++i) {
        PetStatus pet = PetSlot(i);
        if (!pet.state) continue;
        ++pets;
        ui::Text(ui::kWhite, "%s nv %d", pet.name[0] ? pet.name : SpeciesName(pet.species).c_str(), pet.level);
        if (pet.state == 2) { Life(pet.hp, pet.maxHp); ImGui::SameLine(); }
        else ui::Text(pet.state == 3 ? ui::kRed : ui::kGrey, pet.state == 3 ? "Desmaiado" : "Chegando...");
        ImGui::PushID(i);
        if (ui::Button("Guardar")) slot = i;
        ImGui::PopID();
    }
    if (!pets) ui::Text(ui::kGrey, "Nenhum pet equipado.");
    for (int i = 0; i < kMercenaries; ++i) { int job, s; float a, b; hired += MercenaryAt(i, &job, &a, &b, &s); }
    char title[48];
    snprintf(title, sizeof(title), "Contratados (%d de %d)", hired, (int)kMercenaries);
    ui::Heading(title);
    for (int i = 0; i < kMercenaries; ++i) {
        int job, seconds;
        float life, most;
        if (!MercenaryAt(i, &job, &life, &most, &seconds)) continue;
        if (*MercenaryName(i)) ui::Text(ui::kWhite, "%s, %s nv %d", MercenaryName(i), MercenaryJob(job), Field<int>(player, kLevel));
        else ui::Text(ui::kWhite, "%s nv %d", MercenaryJob(job), Field<int>(player, kLevel));
        if (seconds < 0) ui::Text(ui::kRed, "Caiu na masmorra");
        else if (seconds) ui::Text(ui::kRed, "Volta em %d s", seconds);
        else { Life(life, most); ImGui::SameLine(); }
        ImGui::PushID(100 + i);
        if (g_asking == i) {
            if (ui::Button("Confirmar")) dismiss = i;
            ImGui::SameLine();
            if (ui::Button("Cancelar")) g_asking = -1;
        } else if (ui::Button("Dispensar")) g_asking = i;
        ImGui::PopID();
    }
    if (!hired) ui::Text(ui::kGrey, "Ninguém. Converse com os viajantes que encontrar pelo mundo.");
    int count, most, cooldown;
    if (PathStatus(&count, &most, &cooldown)) ui::Text(ui::kGreen, "%s: %d de %d", Cfg().path == 1 ? "Espíritos" : "Erguidos", count, most);
    ui::Note("Guardar devolve o pet para a mochila. Quem é dispensado vai embora de vez, sem devolver as moedas.");
    if (main) PetMainReturn();
    if (slot >= 0) PetSlotReturn(slot);
    if (dismiss >= 0) { DismissMercenary(dismiss); g_asking = -1; Sound(); }
}

void OpenTeam() { g_asking = -1; OpenDialog(TeamDialog); }

} // namespace cwe
