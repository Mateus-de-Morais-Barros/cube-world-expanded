// Cube World Expanded - volume of the sounds, by kind
//
// Every sound of the game goes through 0x484350 (thiscall: id, position, volume, pitch), a switch
// of 101 ids, each one a .wav. After it the game multiplies by its own "Sound FX Volume"
// (gc+0x184). This version has no music: nothing calls the function that would play it (0x623980).
#include "gameapi.h"

namespace cwe {
using namespace game;

static int KindOf(int id) {
    if (id <= 25 || id == 27 || id == 48 || id == 52 || id == 53 || id == 81 || id == 82) return kSoundCombat;  // 52, 53: traps
    if ((id >= 36 && id <= 42) || id == 55 || id == 56 || (id >= 91 && id <= 93)) return kSoundMagic;
    if (id == 28 || id == 43 || id == 49 || id == 50) return kSoundVoices;
    if (id >= 60 && id <= 80) return kSoundGroans;
    if (id == 26 || (id >= 31 && id <= 35)) return kSoundSteps;
    if (id == 51 || id == 54 || (id >= 94 && id <= 100)) return kSoundWorld;  // gate, lever, birds, crickets, owls
    return kSoundItems;  // menus, items, craft, level, mission
}

typedef void(__thiscall * PlaySound_t)(void* gc, int id, const void* pos, float volume, float pitch);
static PlaySound_t o_PlaySound = nullptr;
static void __fastcall Hook_PlaySound(void* gc, void* /*edx*/, int id, const void* pos, float volume, float pitch) {
    volume *= (float)Cfg().soundMaster * (float)Cfg().soundKinds[KindOf(id)] / 10000.0f;
    if (volume <= 0) return;
    o_PlaySound(gc, id, pos, volume, pitch);
}

// While a slider moves, one sound of that kind now and then. kind < 0 = the master volume.
void SoundSample(int kind) {
    static const int samples[kSoundKinds] = { 1, 60, 38, 50, 32, 94, 58 };
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (!o_PlaySound || !Gc() || now - last < 350) return;
    last = now;
    Sound(kind < 0 ? 0x55 : samples[kind]);
}

int GameSoundVolume() { return Gc() ? Field<int>(Gc(), 0x184) : 100; }

void InstallSound() {
    static const unsigned char start[] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8 };
    o_PlaySound = (PlaySound_t)DetourCode(Addr(0x484350), start, sizeof(start), (void*)Hook_PlaySound);
    Log("Som: volumes por tipo=%s", o_PlaySound ? "ok" : "FALHOU");
}

} // namespace cwe
