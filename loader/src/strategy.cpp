// Cube World Expanded - strategy mode: camera from above and orders to the player's creatures
//
// The camera angles (gc+0x1A4 tilt, 90 = level, 180 = down; +0x1AC direction; +0x1B0/+0x1B8 the
// wanted ones) and distance (+0x1C0) are the game's own, so the mouse is taken from the game and
// used here: left button selects, right button gives orders. The hero is one more unit: orders
// are carried out by allies.cpp, for it too. The keyboard moves the camera: at 0x49C782 the game
// puts the camera on the hero before pulling it back; we put it on a point of our own.
#include "gameapi.h"
#include "gameui.h"
#include <algorithm>
#include <vector>

namespace cwe {
using namespace game;

static bool g_on = false;
static double g_focus[3];  // what the camera looks at
static double g_goalZ = 0;
static bool g_rock = false;
static float g_tilt = 145, g_yaw = 0, g_far = 30, g_oldTilt = 90, g_oldFar = 5;
static std::vector<int64_t> g_selected;
static ImVec2 g_dragFrom;
static bool g_dragging = false;
static double g_markX, g_markY, g_markZ;
static DWORD g_markAt = 0;
static bool g_markAttack = false;

struct Unit { int64_t id; double x, y, z; float life, most, size, tall; bool enemy, hero; };
static std::vector<Unit> g_units;

bool StrategyOn() { return g_on; }
bool StrategyUnderRock() { return g_rock; }
bool StrategyFocus(double* at) {
    if (g_on) for (int i = 0; i < 3; ++i) at[i] = g_focus[i];
    return g_on;
}

void StrategyToggle() {
    if (!g_on && !InWorld()) return;
    g_on = !g_on;
    void* gc = Gc();
    if (g_on) {
        g_oldTilt = Field<float>(gc, 0x1B0);
        g_oldFar = Field<float>(gc, 0x1C0);
        g_yaw = Field<float>(gc, 0x1B8);
        StopWalking(nullptr);
        for (int i = 0; i < 3; ++i) g_focus[i] = Coord(Player(), i);
        g_goalZ = g_focus[2] + 1;
        int64_t me = Field<int64_t>(Player(), kId);
        g_selected.assign(1, me);
        { Lock lock; GiveOrder(me, g_focus[0], g_focus[1], g_focus[2], 0); }  // holds its place, like the others
        OverlaySetStatus("Modo estratégia: clique ou arraste para selecionar, botão direito para mandar ir ou atacar");
    } else if (gc) {
        Field<float>(gc, 0x1B0) = g_oldTilt;
        Field<float>(gc, 0x1C0) = g_oldFar;
        g_dragging = false;
        if (InWorld()) { Lock lock; for (auto& u : g_units) ClearOrder(u.id); ClearOrder(Field<int64_t>(Player(), kId)); }  // back to the hero
    }
    ImGuiIO& io = ImGui::GetIO();
    if (g_on) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    InputMenuToggled(g_on);
}

// ---------------------------------------------------------------- screen and world
struct View { double at[3]; double f[3], r[3], u[3]; float px, py, w, h; };
static bool CurrentView(View* v) {
    void* gc = Gc();
    float focal[2];
    if (!gc || !CameraFocal(focal)) return false;
    double tilt = Field<float>(gc, 0x1A4) * 3.14159265 / 180, yaw = Field<float>(gc, 0x1AC) * 3.14159265 / 180;
    for (int i = 0; i < 3; ++i) v->at[i] = (double)Field<int64_t>(gc, 0x140 + i * 8) / 65536.0;
    double hx = sin(yaw), hy = -cos(yaw);
    v->f[0] = hx * sin(tilt); v->f[1] = hy * sin(tilt); v->f[2] = cos(tilt);
    v->u[0] = -hx * cos(tilt); v->u[1] = -hy * cos(tilt); v->u[2] = sin(tilt);
    v->r[0] = cos(yaw); v->r[1] = sin(yaw); v->r[2] = 0;
    v->px = focal[0]; v->py = focal[1];
    v->w = ImGui::GetIO().DisplaySize.x; v->h = ImGui::GetIO().DisplaySize.y;
    return true;
}
static double Dot(const double* a, const double* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static bool Project(const View& v, double x, double y, double z, ImVec2* out) {
    double d[3] = { x - v.at[0], y - v.at[1], z - v.at[2] };
    double depth = Dot(d, v.f);
    if (depth < 0.5) return false;
    out->x = (float)(v.w * 0.5 * (1 + Dot(d, v.r) / depth * v.px));
    out->y = (float)(v.h * 0.5 * (1 - Dot(d, v.u) / depth * v.py));
    return true;
}

bool ScreenPoint(double x, double y, double z, float* sx, float* sy) {
    View v;
    ImVec2 p;
    if (!CurrentView(&v) || !Project(v, x, y, z, &p)) return false;
    *sx = p.x; *sy = p.y;
    return true;
}

// Ground under the mouse; over a tree, the ground below it. Lock first.
static bool Ground(const View& v, ImVec2 mouse, double* out) {
    double sx = (mouse.x / v.w * 2 - 1) / v.px, sy = (1 - mouse.y / v.h * 2) / v.py, d[3];
    for (int i = 0; i < 3; ++i) d[i] = v.f[i] + v.r[i] * sx + v.u[i] * sy;
    double hero = g_focus[2];
    for (double t = 1; t < 420; t += 0.4) {
        int x = (int)(v.at[0] + d[0] * t), y = (int)(v.at[1] + d[1] * t), z = (int)(v.at[2] + d[2] * t);
        if (!SolidBlock(x, y, z)) continue;
        // One step back: on a trunk or a wall, the ground in front of it.
        x = (int)(v.at[0] + d[0] * (t - 0.8)); y = (int)(v.at[1] + d[1] * (t - 0.8));
        int best = z + 1;
        for (int k = z + 1; k > z - 45; --k)
            if (SolidBlock(x, y, k - 1) && !SolidBlock(x, y, k) && !SolidBlock(x, y, k + 1) && fabs(k - hero) < fabs(best - hero)) best = k;
        out[0] = x + 0.5; out[1] = y + 0.5; out[2] = best + 0.5;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- every frame
static bool Selected(int64_t id) { return std::find(g_selected.begin(), g_selected.end(), id) != g_selected.end(); }

static bool Down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

static void MoveCamera(bool focused) {  // WASD, arrows or the mouse at the edge of the screen; space = hero
    static DWORD last = 0;
    DWORD now = GetTickCount();
    double seconds = (now - last) / 1000.0;
    last = now;
    if (seconds > 0.2) seconds = 0.2;
    ImGuiIO& io = ImGui::GetIO();
    bool inside = io.MousePos.x >= 0 && io.MousePos.y >= 0 && io.MousePos.x <= io.DisplaySize.x && io.MousePos.y <= io.DisplaySize.y;
    if (focused) {
        double ahead = 0, side = 0;
        if (Down('W') || Down(VK_UP) || (inside && io.MousePos.y <= 4)) ahead += 1;
        if (Down('S') || Down(VK_DOWN) || (inside && io.MousePos.y >= io.DisplaySize.y - 5)) ahead -= 1;
        if (Down('D') || Down(VK_RIGHT) || (inside && io.MousePos.x >= io.DisplaySize.x - 5)) side += 1;
        if (Down('A') || Down(VK_LEFT) || (inside && io.MousePos.x <= 4)) side -= 1;
        double yaw = g_yaw * 3.14159265 / 180, speed = std::max(16.0, g_far * 0.9) * seconds;
        float focal[2];
        if (CameraFocal(focal) && focal[0] < 0) side = -side;  // the game draws the world mirrored
        g_focus[0] += (sin(yaw) * ahead + cos(yaw) * side) * speed;
        g_focus[1] += (-cos(yaw) * ahead + sin(yaw) * side) * speed;
        if (Down(VK_SPACE)) for (int i = 0; i < 2; ++i) g_focus[i] = Coord(Player(), i);
    }
    // The world only exists around the hero.
    double dx = g_focus[0] - Coord(Player(), 0), dy = g_focus[1] - Coord(Player(), 1), d = sqrt(dx * dx + dy * dy);
    if (d > 150) { g_focus[0] = Coord(Player(), 0) + dx * 150 / d; g_focus[1] = Coord(Player(), 1) + dy * 150 / d; }
    g_goalZ = GroundAt(g_focus[0], g_focus[1], g_goalZ) + 1;
    g_rock = RockAbove(g_focus[0], g_focus[1], g_goalZ);
    double part = seconds * 6;
    g_focus[2] += (g_goalZ - g_focus[2]) * (part > 1 ? 1 : part);
}

void StrategyUpdate(bool focused) {
    if (!g_on) return;
    if (!InWorld() || Field<float>(Player(), kLife) <= 0) { StrategyToggle(); return; }
    if (MenuOpen()) return;
    void* gc = Gc();
    Field<float>(gc, 0x1A4) = Field<float>(gc, 0x1B0) = g_tilt;
    Field<float>(gc, 0x1AC) = Field<float>(gc, 0x1B8) = g_yaw;
    Field<float>(gc, 0x1C0) = g_far;
    Lock lock;
    MoveCamera(focused);
    g_units.clear();
    int64_t me = Field<int64_t>(Player(), kId);
    EachCreature([&](void* c) {
        bool hero = c == Player();
        bool mine = hero || (Field<unsigned char>(c, kHostility) == 5 && Field<int64_t>(c, kOwner) == me);
        bool enemy = Field<unsigned char>(c, kHostility) == 1;
        if ((!mine && !enemy) || Field<float>(c, kLife) <= 0 || Distance(c, Player()) > 220) return;
        Unit u = { Field<int64_t>(c, kId), Coord(c, 0), Coord(c, 1), Coord(c, 2), Field<float>(c, kLife), MaxLife(c), Field<float>(c, 0x80), Field<float>(c, 0x88), enemy, hero };
        g_units.push_back(u);
    });
}

static void Order(const View& v, ImVec2 mouse) {
    if (g_selected.empty()) { OverlaySetStatus("Selecione alguém do grupo primeiro"); return; }
    const Unit* enemy = nullptr;
    float best = 42;
    for (auto& u : g_units) {
        ImVec2 p;
        if (!u.enemy || !Project(v, u.x, u.y, u.z, &p)) continue;
        float d = hypotf(p.x - mouse.x, p.y - mouse.y);
        if (d < best) { best = d; enemy = &u; }
    }
    Lock lock;
    double at[3];
    if (enemy) { at[0] = enemy->x; at[1] = enemy->y; at[2] = enemy->z; }
    else if (!Ground(v, mouse, at)) return;
    int n = 0, count = (int)g_selected.size(), side = (int)ceil(sqrt((double)count));
    for (int64_t id : g_selected) {  // in a square, 3 blocks apart
        double dx = enemy ? 0 : (n % side - (side - 1) * 0.5) * 3, dy = enemy ? 0 : (n / side - (side - 1) * 0.5) * 3;
        GiveOrder(id, at[0] + dx, at[1] + dy, at[2], enemy ? enemy->id : 0);
        ++n;
    }
    g_markX = at[0]; g_markY = at[1]; g_markZ = at[2];
    g_markAt = GetTickCount();
    g_markAttack = enemy != nullptr;
    Sound();
}

static void Ring(ImDrawList* dl, const View& v, double x, double y, double z, double radius, ImU32 color) {
    ImVec2 points[20];
    for (int i = 0; i < 20; ++i)
        if (!Project(v, x + cos(i * 0.31416) * radius, y + sin(i * 0.31416) * radius, z, &points[i])) return;
    dl->AddPolyline(points, 20, color, ImDrawFlags_Closed, 2.0f);
}

void StrategyDraw() {
    View v;
    if (!g_on || !InWorld() || !CurrentView(&v)) return;
    ImGuiIO& io = ImGui::GetIO();
    auto dl = ImGui::GetBackgroundDrawList();
    bool overUi = io.WantCaptureMouse;

    for (auto& u : g_units) {  // a dot over each one, in the colour its name would have
        bool picked = !u.enemy && Selected(u.id);
        ImU32 color = u.enemy ? IM_COL32(255, 60, 50, 255) : u.hero ? IM_COL32(255, 255, 255, 255) : IM_COL32(0, 200, 255, 255);
        if (picked) Ring(dl, v, u.x, u.y, u.z - u.tall * 0.5 + 0.1, 0.7 + u.size * 0.5, IM_COL32(120, 255, 120, 90));
        ImVec2 p;
        if (!Project(v, u.x, u.y, u.z + u.tall * 0.6, &p)) continue;
        float r = u.hero ? 6.0f : 4.5f;
        dl->AddRectFilled(ImVec2(p.x - r - 1.5f, p.y - r - 1.5f), ImVec2(p.x + r + 1.5f, p.y + r + 1.5f), IM_COL32(0, 0, 0, 190));
        dl->AddRectFilled(ImVec2(p.x - r, p.y - r), ImVec2(p.x + r, p.y + r), color);
        if (u.most > 0 && u.life < u.most * 0.995f) {  // hurt: life under the dot
            float part = u.life / u.most;
            dl->AddRectFilled(ImVec2(p.x - 15, p.y + r + 3), ImVec2(p.x + 15, p.y + r + 7), IM_COL32(0, 0, 0, 170));
            dl->AddRectFilled(ImVec2(p.x - 14, p.y + r + 4), ImVec2(p.x - 14 + 28 * part, p.y + r + 6), color);
        }
    }
    DWORD age = GetTickCount() - g_markAt;
    if (g_markAt && age < 900) Ring(dl, v, g_markX, g_markY, g_markZ - 0.4, 0.6 + (900 - age) / 450.0, g_markAttack ? IM_COL32(255, 80, 60, 150) : IM_COL32(120, 255, 120, 150));

    if (!overUi) {
        if (io.MouseWheel != 0) g_far = std::min(120.0f, std::max(8.0f, g_far * (io.MouseWheel > 0 ? 0.85f : 1.18f)));
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
            g_yaw += io.MouseDelta.x * 0.25f;
            g_tilt = std::min(172.0f, std::max(115.0f, g_tilt + io.MouseDelta.y * 0.15f));
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { g_dragFrom = io.MousePos; g_dragging = true; }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) Order(v, io.MousePos);
    }
    if (g_dragging) {
        ImVec2 a(std::min(g_dragFrom.x, io.MousePos.x), std::min(g_dragFrom.y, io.MousePos.y)), b(std::max(g_dragFrom.x, io.MousePos.x), std::max(g_dragFrom.y, io.MousePos.y));
        bool box = b.x - a.x > 8 || b.y - a.y > 8;
        if (box) { dl->AddRectFilled(a, b, IM_COL32(90, 255, 90, 30)); dl->AddRect(a, b, IM_COL32(90, 255, 90, 230), 0, 0, 2); }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            g_dragging = false;
            if (!io.KeyShift) g_selected.clear();
            float best = 40;
            int64_t one = 0;
            for (auto& u : g_units) {
                ImVec2 p;
                if (u.enemy || !Project(v, u.x, u.y, u.z, &p)) continue;
                if (box) { if (p.x >= a.x && p.x <= b.x && p.y >= a.y && p.y <= b.y && !Selected(u.id)) g_selected.push_back(u.id); continue; }
                float d = hypotf(p.x - a.x, p.y - a.y);
                if (d < best) { best = d; one = u.id; }
            }
            if (one && !Selected(one)) g_selected.push_back(one);
        }
    }

    // Buttons at the bottom, over the skill bar.
    ImGui::SetNextWindowPos(ImVec2(v.w * 0.5f, v.h - ui::Px(130)), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    if (ui::Begin("##strategy", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        int mine = 0;
        for (auto& u : g_units) mine += !u.enemy;
        ui::Text(ui::kCyan, "Modo estratégia: %d de %d selecionados", (int)g_selected.size(), mine);
        if (ui::Button("Todos")) { g_selected.clear(); for (auto& u : g_units) if (!u.enemy) g_selected.push_back(u.id); }
        ImGui::SameLine();
        if (ui::Button("Seguir o herói")) { Lock lock; for (int64_t id : g_selected) if (id != Field<int64_t>(Player(), kId)) ClearOrder(id); }
        ImGui::SameLine();
        if (ui::Button("Parar aqui")) { Lock lock; for (auto& u : g_units) if (!u.enemy && Selected(u.id)) GiveOrder(u.id, u.x, u.y, u.z, 0); }
        ImGui::SameLine();
        if (ui::Button("Ir ao herói")) for (int i = 0; i < 2; ++i) g_focus[i] = Coord(Player(), i);
        ImGui::SameLine();
        if (ui::Button("Sair")) StrategyToggle();
    }
    ui::End();
    ui::Cursor(ImGui::GetForegroundDrawList(), io.MousePos);
}

// The time left of the raised ones, over them.
void RaisedDraw() {
    View v;
    RaisedOne list[16];
    if (Cfg().path != 2 || !MiniMapVisible() || BigMapVisible() || MenuOpen() || !InWorld() || !CurrentView(&v)) return;
    int n;
    { Lock lock; n = RaisedList(list, 16); }
    auto dl = ImGui::GetBackgroundDrawList();
    for (int i = 0; i < n; ++i) {
        auto& u = list[i];
        ImVec2 p;
        if (!Project(v, u.x, u.y, u.z + u.tall * 0.5 + (g_on ? 0.9 : 0.35), &p)) continue;
        char text[16];
        snprintf(text, sizeof(text), "%d s", u.seconds);
        ImVec2 size = ImGui::CalcTextSize(text);
        dl->AddText(ImVec2((float)(int)(p.x - size.x * 0.5f), (float)(int)(p.y - size.y)), u.seconds > 15 ? IM_COL32(120, 255, 160, 255) : IM_COL32(255, 180, 70, 255), text);
    }
}

// ---------------------------------------------------------------- the game's side
typedef void*(__thiscall * Assign_t)(void* to, const void* from);
static void* __fastcall Hook_CameraAt(int64_t* to, void* /*edx*/, int64_t* from) {  // from = gc+0x158, used again below
    if (g_on) for (int i = 0; i < 3; ++i) from[i] = (int64_t)(g_focus[i] * 65536.0);
    return ((Assign_t)Addr(0x42C5B0))(to, from);
}

typedef bool(__cdecl * NotEnd_t)(void* a, void* b);
static bool __cdecl Hook_FirstName(void* a, void* b) {  // loop over the names above the creatures
    return !g_on && ((NotEnd_t)Addr(0x4A8F20))(a, b);
}

// Keys of the game (vtable entry 0x6FFDD0). ESC used to show only the cursor and the icon bar.
typedef void(__thiscall * Key_t)(void* gc, unsigned key);
typedef void(__thiscall * ToggleMenu_t)(void* gc);
typedef bool(__thiscall * Shown_t)(void* widget);
static void __fastcall Hook_Key(void* gc, void* /*edx*/, unsigned key) {
    auto original = (Key_t)Addr(0x47E1B0);
    unsigned char vk = (unsigned char)key;
    if (vk == 'O' && !TypingInGame()) return;
    if (vk != VK_ESCAPE) { original(gc, key); return; }
    if (BuildPlacing()) { BuildCancel(); return; }  // only gives up building
    unsigned char before = Field<unsigned char>(gc, 0x8008F2);
    original(gc, key);
    unsigned char now = Field<unsigned char>(gc, 0x8008F2);
    void* menu = Field<void*>(gc, 0x800910);
    if (now == before || !menu || !Player()) return;
    if (((Shown_t)Addr(0x47FA10))(menu) != (now != 0)) ((ToggleMenu_t)Addr(0x488D00))(gc);
}

static bool Protect(void* at, size_t size, const void* bytes) {
    DWORD old;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, bytes, size);
    VirtualProtect(at, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    return true;
}

// Light of the lantern: reach = quality * 8 + 10 blocks (0x4AF872, lea eax, [eax*8+0Ah]).
static bool PatchLantern() {
    auto code = (unsigned char*)Addr(0x4AF872);
    static const unsigned char expected[] = { 0x8D, 0x04, 0xC5, 0x0A, 0, 0, 0 };
    if (memcmp(code, expected, 7) != 0) return false;
    auto t = (unsigned char*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) return false;
    int* times = &Cfg().lanternRange;
    memcpy(t, expected, 7);
    t[7] = 0x0F; t[8] = 0xAF; t[9] = 0x05;  // imul eax, [times]
    memcpy(t + 10, &times, 4);
    t[14] = 0xC3;
    unsigned char call[7] = { 0xE8, 0, 0, 0, 0, 0x90, 0x90 };
    int rel = (int)((ULONG_PTR)t - ((ULONG_PTR)code + 5));
    memcpy(call + 1, &rel, 4);
    return Protect(code, 7, call);
}

// Drawing of a creature (0x4B5DB2; this = creature + 0x1498, 6th argument = colour of the light
// on it): the raised ones glow like ghosts, brighter than anything else.
typedef int(__thiscall * DrawCreature_t)(void*, void*, void*, void*, void*, void*, const float*, void*, void*, int, void*);
static int __fastcall Hook_DrawCreature(void* self, void* /*edx*/, void* a, void* b, void* c, void* d, void* e, const float* light, void* f, void* g, int h, void* i) {
    float tinted[4];
    if (light && RaisedId(Field<int64_t>((char*)self - 0x1498, kId))) {
        tinted[0] = light[0] * 0.9f; tinted[1] = light[1] * 2.8f; tinted[2] = light[2] * 2.3f; tinted[3] = 1.0f;
        light = tinted;
    }
    return ((DrawCreature_t)Addr(0x4128F0))(self, a, b, c, d, e, light, f, g, h, i);
}

void InstallStrategy() {
    bool camera = PatchCallSite(0x49C782, 0x42C5B0, (void*)Hook_CameraAt);
    bool names = PatchCallSite(0x499ED7, 0x4A8F20, (void*)Hook_FirstName);
    auto slot = (DWORD*)Addr(0x6FFDD0);
    bool keys = *slot == (DWORD)Addr(0x47E1B0);
    if (keys) { DWORD hook = (DWORD)(ULONG_PTR)(void*)Hook_Key; keys = Protect(slot, 4, &hook); }
    bool light = PatchLantern(), colour = PatchCallSite(0x4B5DB2, 0x4128F0, (void*)Hook_DrawCreature);
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Estrategia: camera=%s nomes=%s teclas=%s lanterna=%s cor=%s", st(camera), st(names), st(keys), st(light), st(colour));
}

} // namespace cwe
