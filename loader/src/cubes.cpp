// Cube World Expanded - colour of the cubes added to a weapon
//
// 0x471B60 draws the cubes added to an item (32 at most: x, y, z, material), over its model. The
// colour came from the material alone (0x4C7250: every wood is 0.4, 0.3, 0.2), never the same as
// the wood of the weapon. Now it is taken from the model: for the material the item is made of,
// and for wood (handles), the most common colour of that kind in it. Other materials, and the
// spirits that glow, keep their own. The customization bench draws by itself (0x58AD99, 0x58B470),
// so there the added cubes keep the plain colour, and pulse to stand out.
//
// Which cubes the bench offers (0x588500): the weapon's own material, and the spirits (type 11.14,
// materials 0x80..0x83) with a power from the weapon's - 10 up to the weapon's. The lower limit is
// gone, and the spirits that are too strong are listed beside the bench with the power they ask.
#include "gameapi.h"
#include "gameui.h"
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <map>

namespace cwe {
using namespace game;

typedef float*(__cdecl * MaterialColor_t)(float* out, int material, const float* light, float alpha);
static void* g_item = nullptr;  // written by the thunk below

struct Color { float c[3]; int count; };

// Vertices of a model: 8 bytes, position and D3DCOLOR (+0x34 buffer, +0x3C how many).
static bool Palette(void* model, std::vector<Color>* out) {
    auto buffer = Field<IDirect3DVertexBuffer9*>(model, 0x34);
    int count = Field<int>(model, 0x3C);
    D3DVERTEXBUFFER_DESC desc;
    if (!buffer || count <= 0 || FAILED(buffer->GetDesc(&desc)) || desc.Size < (UINT)count * 8) return false;
    unsigned char* v = nullptr;
    if (FAILED(buffer->Lock(0, (UINT)count * 8, (void**)&v, D3DLOCK_READONLY)) || !v) return false;
    std::map<unsigned, int> found;
    for (int i = 0; i < count; ++i) { unsigned c; memcpy(&c, v + i * 8 + 4, 4); ++found[c & 0xFFFFFF]; }
    buffer->Unlock();
    for (auto& f : found) {
        Color c = { { (float)(f.first >> 16 & 255), (float)(f.first >> 8 & 255), (float)(f.first & 255) }, f.second };
        out->push_back(c);
    }
    return !out->empty();
}

// Brightness and hue apart: the same wood may be lighter, but steel is not a dark wood.
static float Differ(const float* a, const float* b) {
    float la = a[0] * 0.3f + a[1] * 0.59f + a[2] * 0.11f, lb = b[0] * 0.3f + b[1] * 0.59f + b[2] * 0.11f, dot = 0, ma = 0, mb = 0;
    for (int i = 0; i < 3; ++i) { float x = a[i] - la, y = b[i] - lb; dot += x * y; ma += x * x; mb += y * y; }
    ma = sqrtf(ma); mb = sqrtf(mb);
    float hue = ma > 20 && mb > 20 ? 150 * (1 - dot / (ma * mb)) : ma > 20 || mb > 20 ? 80.0f : 0.0f;
    return fabsf(la - lb) * 0.6f + hue;
}

struct Found { bool ok; float c[3]; };
static const Found& ColorIn(void* model, int material) {
    static std::map<std::pair<void*, int>, Found> known;
    auto key = std::make_pair(model, material);
    auto it = known.find(key);
    if (it != known.end()) return it->second;
    Found& f = known[key];
    f.ok = false;
    std::vector<Color> palette;
    if (!Palette(model, &palette)) return f;
    const float white[4] = { 1, 1, 1, 1 };
    float own[4];
    ((MaterialColor_t)Addr(0x4C7250))(own, material, white, 1.0f);
    for (int i = 0; i < 3; ++i) own[i] *= 255;
    float best = 1e9f;
    for (auto& c : palette) best = std::min(best, Differ(own, c.c));
    if (best > 60) return f;
    int most = 0;
    for (auto& c : palette)
        if (Differ(own, c.c) <= best + 20 && c.count > most) { most = c.count; f.ok = true; for (int i = 0; i < 3; ++i) f.c[i] = c.c[i] / 255; }
    return f;
}

static float* __cdecl CubeColor(float* out, int material, const float* light, float alpha) {
    ((MaterialColor_t)Addr(0x4C7250))(out, material, light, alpha);
    material &= 0xFF;
    void* item = g_item;
    if (!Cfg().cubeColors || !item || !light || material >= 0x80 || !Gc()) return out;
    if (material != 2 && material != Field<unsigned char>(item, 0x0D)) return out;
    typedef void*(__thiscall * ModelOf_t)(void* models, void* item);
    void* model = ((ModelOf_t)Addr(0x4EC400))((char*)Gc() + 0x300, item);
    if (!model) return out;
    const Found& f = ColorIn(model, material);
    if (f.ok) for (int i = 0; i < 3; ++i) out[i] = f.c[i] * light[i];
    return out;
}

// The bench: the added cubes pulse, so they can be told from the model whatever the colours.
static float* __cdecl BenchColor(float* out, int material, const float* light, float alpha) {
    ((MaterialColor_t)Addr(0x4C7250))(out, material, light, alpha);
    float pulse = 1.25f + 0.35f * sinf((float)(GetTickCount() % 1200) * 6.2832f / 1200);
    if (Cfg().cubeColors) for (int i = 0; i < 3; ++i) out[i] = out[i] * pulse + 0.06f * pulse;
    return out;
}

// ---------------------------------------------------------------- spirits the weapon cannot take yet
static int PowerOf(const void* item) { return ((int(__thiscall*)(const void*))Addr(0x4C76A0))(item); }

static void* BenchItem() {
    void* gc = Gc();
    if (!gc || !Player()) return nullptr;
    void* window = Field<void*>(gc, 0x8008DC);
    void* node = window ? Field<void*>(window, 0x3C) : nullptr;
    int* visible = node ? Field<int*>(node, 0x94) : nullptr;
    if (!visible || !visible[Field<int>(node, 0x68)]) return nullptr;
    void* bench = Field<void*>(gc, 0x8008F4);
    return bench ? Field<void*>(bench, 0x160) : nullptr;
}

struct Spirit { int material, power, count; std::string name; };
static std::vector<Spirit> StrongSpirits() {
    std::vector<Spirit> list;
    void* weapon = BenchItem();
    if (!weapon) return list;
    int limit = PowerOf(weapon);
    EachStack([&](int* count, unsigned char* item) {
        if (item[0] != 11 || item[1] != 14 || item[0x0D] < 0x80 || item[0x0D] > 0x83) return true;
        int power = PowerOf(item);
        if (power <= limit) return true;
        for (auto& s : list) if (s.material == item[0x0D] && s.power == power) { s.count += *count; return true; }
        list.push_back({ item[0x0D], power, *count, ItemLabel(item) });
        return true;
    });
    std::sort(list.begin(), list.end(), [](const Spirit& a, const Spirit& b) { return a.power != b.power ? a.power < b.power : a.material < b.material; });
    return list;
}

bool BenchVisible() { return BenchItem() != nullptr; }

void BenchDraw() {
    std::vector<Spirit> list = StrongSpirits();
    if (list.empty()) return;
    ImGuiIO& io = ImGui::GetIO();  // right of the bag, whose window ends at 0.605 of the width
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.611f, io.DisplaySize.y * 0.236f), ImGuiCond_FirstUseEver);
    if (ui::Begin("###cwebench", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ui::Text(ui::kCyan, "Fortes demais para esta arma");
        ui::Text(ui::kGrey, "Poder da arma: %d", PowerOf(BenchItem()));
        int shown = 0;
        for (auto& s : list) {
            if (++shown > 8) { ui::Text(ui::kGrey, "e mais %d", (int)list.size() - 8); break; }
            const float white[4] = { 1, 1, 1, 1 };
            float c[4];
            ((MaterialColor_t)Addr(0x4C7250))(c, s.material, white, 1.0f);
            for (float& v : c) v = std::max(0.0f, std::min(v, 1.0f));
            ui::Text(ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], 0.75f)), "%dx %s", s.count, s.name.c_str());
            ImGui::SameLine();
            ui::Text(ui::kGrey, "precisa de arma de poder %d", s.power);
        }
    }
    ui::End();
}

static bool AllowWeakSpirits() {
    auto code = (unsigned char*)Addr(0x5887CC);
    static const unsigned char expected[] = { 0x8D, 0x70, 0xF6 }, first[] = { 0x31, 0xF6, 0x90 };  // lea esi, [eax-0Ah] -> xor esi, esi
    DWORD old;
    if (memcmp(code, expected, 3) != 0 || !VirtualProtect(code, 3, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(code, first, 3);
    VirtualProtect(code, 3, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, 3);
    return true;
}

void InstallCubes() {
    // ebx holds the item at the call: keep it and go on to CubeColor with the same arguments.
    auto t = (unsigned char*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    bool ok = false;
    if (t) {
        void* item = &g_item;
        t[0] = 0x89; t[1] = 0x1D; memcpy(t + 2, &item, 4);  // mov [g_item], ebx
        t[6] = 0xE9;
        int rel = (int)((ULONG_PTR)(void*)CubeColor - ((ULONG_PTR)t + 11));
        memcpy(t + 7, &rel, 4);
        ok = PatchCallSite(0x471CC7, 0x4C7250, t);
    }
    bool bench = PatchCallSite(0x58B470, 0x4C7250, (void*)BenchColor);
    bool weak = AllowWeakSpirits();
    Log("Cubos da arma: cor=%s bancada=%s espiritos=%s", ok ? "ok" : "FALHOU", bench ? "ok" : "FALHOU", weak ? "ok" : "FALHOU");
}

} // namespace cwe
