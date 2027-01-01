// Cube World Expanded - the game's look for our windows
//
// Same font (resource1.dat, a TrueType file that stays in the player's installation), black
// translucent panels, white frame with stepped corners, square white buttons, black outline
// around the text and the game's own click sound.
#include "common.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "gameui.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace cwe {

static bool g_gameFont = false;

void GameStyleSetup() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = s.GrabRounding = s.TabRounding = s.ScrollbarRounding = 0;
    s.WindowBorderSize = s.PopupBorderSize = 0;  // GameStyleFrames draws them
    s.FrameBorderSize = 2;
    s.TabBorderSize = 0; s.TabBarBorderSize = 2; s.TabBarOverlineSize = 0;
    s.WindowPadding = ImVec2(18, 16); s.FramePadding = ImVec2(9, 5); s.ItemSpacing = ImVec2(12, 8); s.ItemInnerSpacing = ImVec2(9, 6);
    s.ScrollbarSize = 14; s.GrabMinSize = 12;
    s.AntiAliasedLinesUseTex = false;  // GameStyleOutline tells text from shapes by the texture
    ImVec4* c = s.Colors;
    const ImVec4 white(1, 1, 1, 1), clear(0, 0, 0, 0), black(0, 0, 0, 0.45f), over(0.12f, 0.55f, 0.70f, 0.65f), down(0.10f, 0.75f, 0.90f, 0.80f);
    c[ImGuiCol_Text] = white;                      c[ImGuiCol_TextDisabled] = ImVec4(0.66f, 0.70f, 0.74f, 1);
    c[ImGuiCol_WindowBg] = c[ImGuiCol_PopupBg] = clear;  // ui::Begin and ui::BeginTip draw it
    c[ImGuiCol_ChildBg] = clear;                   c[ImGuiCol_Border] = white;
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 1);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] = c[ImGuiCol_WindowBg];
    c[ImGuiCol_FrameBg] = black;                   c[ImGuiCol_FrameBgHovered] = over; c[ImGuiCol_FrameBgActive] = down;
    c[ImGuiCol_Button] = black;                    c[ImGuiCol_ButtonHovered] = over;  c[ImGuiCol_ButtonActive] = down;
    c[ImGuiCol_Header] = black;                    c[ImGuiCol_HeaderHovered] = over;  c[ImGuiCol_HeaderActive] = down;
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = clear;
    c[ImGuiCol_TabHovered] = over;                 c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = ImVec4(0.10f, 0.55f, 0.70f, 0.9f);
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = white;
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.3f, 1, 1, 1);
    c[ImGuiCol_Separator] = ImVec4(1, 1, 1, 0.45f);
    c[ImGuiCol_ScrollbarBg] = black;
    c[ImGuiCol_ScrollbarGrab] = ImVec4(1, 1, 1, 0.75f); c[ImGuiCol_ScrollbarGrabHovered] = white; c[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.3f, 1, 1, 1);
    c[ImGuiCol_ResizeGrip] = clear; c[ImGuiCol_ResizeGripHovered] = over; c[ImGuiCol_ResizeGripActive] = down;
    c[ImGuiCol_PlotLines] = ImVec4(0.3f, 1, 1, 1);
    s.ScaleAllSizes(Cfg().uiScale);
}

// Adds the game's font; false when the file is not there (the caller loads another one).
bool GameStyleFont(const char* gameDir, ImFont** big) {
    ImGuiIO& io = ImGui::GetIO();
    static const ImWchar ranges[] = { 0x0020, 0x00FF, 0x2013, 0x2026, 0 };
    std::string path = std::string(gameDir) + "resource1.dat";
    if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    ImFontConfig cfg;
    cfg.OversampleH = cfg.OversampleV = 1;  // it is a pixel font: no smoothing
    cfg.PixelSnapH = true;
    float size = (float)(int)(18.0f * Cfg().uiScale + 0.5f);
    g_gameFont = io.Fonts->AddFontFromFileTTF(path.c_str(), size, &cfg, ranges) != nullptr;
    if (g_gameFont) *big = io.Fonts->AddFontFromFileTTF(path.c_str(), (float)(int)(size * 1.25f), &cfg, ranges);
    return g_gameFont;
}

namespace ui {

float Px(float v) { return (float)(int)(v * Cfg().uiScale + 0.5f); }
static ImU32 Col(ImU32 c) { return ImGui::GetColorU32(c); }  // applies the "disabled" alpha

void Frame(ImDrawList* dl, ImVec2 a, ImVec2 b, float cut, ImU32 line, ImU32 back) {
    a = ImVec2((float)(int)a.x, (float)(int)a.y);
    b = ImVec2((float)(int)b.x, (float)(int)b.y);
    const float t = Px(3), c = Px(cut);
    if (back) dl->AddRectFilled(ImVec2(a.x + t, a.y + t), ImVec2(b.x - t, b.y - t), Col(back));
    auto edges = [&](float out, float in, float gap, ImU32 color) {
        dl->AddRectFilled(ImVec2(a.x + gap, a.y - out), ImVec2(b.x - gap, a.y + in), color);
        dl->AddRectFilled(ImVec2(a.x + gap, b.y - in), ImVec2(b.x - gap, b.y + out), color);
        dl->AddRectFilled(ImVec2(a.x - out, a.y + gap), ImVec2(a.x + in, b.y - gap), color);
        dl->AddRectFilled(ImVec2(b.x - in, a.y + gap), ImVec2(b.x + out, b.y - gap), color);
    };
    const ImU32 black = Col(IM_COL32(0, 0, 0, 255));
    edges(t, 0, c > 0 ? c - t : -t, black);
    if (c > 0) {
        for (int i = 0; i < 4; ++i) {
            float sx = i & 1 ? -1.0f : 1.0f, sy = i & 2 ? -1.0f : 1.0f, x = i & 1 ? b.x : a.x, y = i & 2 ? b.y : a.y;
            auto rect = [&](float x0, float y0, float x1, float y1, ImU32 color) {
                float l = x + sx * x0, r = x + sx * x1, u = y + sy * y0, d = y + sy * y1;
                dl->AddRectFilled(ImVec2(l < r ? l : r, u < d ? u : d), ImVec2(l < r ? r : l, u < d ? d : u), color);
            };
            rect(0, c - t, c, c, black);
            if (c > t) rect(c - t, 0, c, c - t, black);
            rect(t, c, c + t, c + t, Col(line));   // the inner step
            rect(c, t, c + t, c, Col(line));
        }
    }
    edges(0, t, c, Col(line));
}

void Label(ImDrawList* dl, ImVec2 centre, ImU32 color, const char* text, float size) {
    ImFont* font = ImGui::GetFont();
    if (size <= 0) size = ImGui::GetFontSize();
    ImVec2 s = font->CalcTextSizeA(size, FLT_MAX, 0, text);
    dl->AddText(font, size, ImVec2((float)(int)(centre.x - s.x * 0.5f), (float)(int)(centre.y - s.y * 0.5f)), Col(color), text);
}

static void Rects(ImDrawList* dl, ImVec2 p, const float (*r)[4], int n, float k, ImU32 color) {
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < n; ++i) {
            float o = pass ? 0 : 3 * k;
            dl->AddRectFilled(ImVec2(p.x + r[i][0] * k - o, p.y + r[i][1] * k - o), ImVec2(p.x + r[i][2] * k + o, p.y + r[i][3] * k + o),
                              Col(pass ? color : IM_COL32(0, 0, 0, 255)));
        }
}

enum Direction { kLeft, kRight, kUp, kDown };
static void Arrow(ImDrawList* dl, ImVec2 centre, Direction dir, ImU32 color) {
    // tip, middle, base: from the narrow end, {start, end, half width}
    static const float side[3][3] = { {0, 5, 3}, {5, 10, 6}, {10, 16, 9} }, up[3][3] = { {0, 5, 3}, {5, 10, 6}, {10, 16, 9} };
    float r[3][4];
    for (int i = 0; i < 3; ++i) {
        const float* s = dir < kUp ? side[i] : up[i];
        float s0 = dir == kLeft || dir == kUp ? s[0] - 8 : 8 - s[1], s1 = dir == kLeft || dir == kUp ? s[1] - 8 : 8 - s[0];
        if (dir < kUp) { r[i][0] = s0; r[i][1] = -s[2]; r[i][2] = s1; r[i][3] = s[2]; }
        else { r[i][0] = -s[2]; r[i][1] = s0; r[i][2] = s[2]; r[i][3] = s1; }
    }
    Rects(dl, ImVec2((float)(int)centre.x, (float)(int)centre.y), r, 3, Cfg().uiScale, color);
}

void Cursor(ImDrawList* dl, ImVec2 p) {  // pointing hand; the finger tip is the hot spot
    static const float hand[][4] = { {-1, 0, 2, 11}, {-4, 11, 16, 19}, {-3, 19, 15, 20}, {2, 6, 12, 11}, {4, 4, 8, 6}, {12, 8, 16, 11} };
    Rects(dl, ImVec2((float)(int)p.x, (float)(int)p.y), hand, 6, 1.0f, kWhite);
}

void Bar(ImDrawList* dl, ImVec2 a, ImVec2 b, float part, ImU32 light, ImU32 dark, const char* text) {
    if (part < 0) part = 0;
    if (part > 1) part = 1;
    // Track with cut corners; the filling has two flat tones, lighter above.
    Frame(dl, a, b, 5, kWhite, IM_COL32(0, 0, 0, 255));
    const float in = 6, cut = 3, end = a.x + in + (b.x - a.x - in * 2) * part, half = (float)(int)((a.y + b.y) * 0.5f);
    auto strip = [&](float x0, float x1, float y0, float y1, ImU32 c) { if (x1 > x0) dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), c); };
    auto fill = [&](float to, ImU32 up, ImU32 low) {
        const float l = a.x + in, r = b.x - in, t = a.y + 5, d = b.y - 5;
        auto row = [&](float inset, float y0, float y1, ImU32 c) { strip(l + inset, to < r - inset ? to : r - inset, y0, y1, c); };
        row(cut, t, t + cut, up); row(0, t + cut, half, up); row(0, half, d - cut, low); row(cut, d - cut, d, low);
    };
    fill(b.x, IM_COL32(38, 38, 38, 255), IM_COL32(28, 28, 28, 255));
    fill(end, light, dark);
    if (text) Label(dl, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), kWhite, text, 13.0f);
}

void Marker(ImDrawList* dl, ImVec2 c, float h, ImU32 color, const char* text) {
    c = ImVec2((float)(int)c.x, (float)(int)c.y);
    const float r[2][4] = { {-h + 3, -h, h - 3, h}, {-h, -h + 3, h, h - 3} };
    Rects(dl, c, r, 2, 1.0f, color);
    if (text) Label(dl, c, IM_COL32(0, 0, 0, 255), text, 16.0f);
}

bool Begin(const char* id, ImGuiWindowFlags flags, ImU32 back) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(Px(18), Px(16)));
    bool open = ImGui::Begin(id, nullptr, flags | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
    dl->PushClipRectFullScreen();
    Frame(dl, a, ImVec2(a.x + s.x, a.y + s.y), 5, kWhite, back);
    dl->PopClipRect();
    return open;
}
void End() { ImGui::End(); }

bool CloseButton() {
    ImVec2 keep = ImGui::GetCursorScreenPos(), a = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
    ImVec2 c(a.x + s.x - Px(22), a.y + Px(22));
    ImGui::SetCursorScreenPos(ImVec2(c.x - Px(13), c.y - Px(13)));
    bool hit = ImGui::InvisibleButton("##close", ImVec2(Px(26), Px(26)));
    float r[9][4];
    int n = 0;
    for (int i = -2; i <= 2; ++i) {
        r[n][0] = i * 2.0f - 1.5f; r[n][1] = i * 2.0f - 1; r[n][2] = i * 2.0f + 1.5f; r[n][3] = i * 2.0f + 1; ++n;
        if (i) { r[n][0] = -i * 2.0f - 1.5f; r[n][1] = i * 2.0f - 1; r[n][2] = -i * 2.0f + 1.5f; r[n][3] = i * 2.0f + 1; ++n; }
    }
    Rects(ImGui::GetWindowDrawList(), c, r, n, Cfg().uiScale, ImGui::IsItemHovered() ? kRed : kWhite);
    ImGui::SetCursorScreenPos(keep);
    return hit;
}

void Tabs(const char* const* names, int count, int* current) {
    ImVec2 at = ImGui::GetWindowPos();
    const float h = Px(38), gap = Px(3);
    float widths[16], total = 0, text = 0;
    if (count > 16) count = 16;
    // Less room around the names when they would go over the width of the panel.
    for (int i = 0; i < count; ++i) text += ImGui::CalcTextSize(names[i]).x + gap * 2;
    float room = (ImGui::GetWindowWidth() - Px(6) - text) / count;
    if (room > Px(24)) room = Px(24);
    if (room < Px(8)) room = Px(8);
    for (int i = 0; i < count; ++i) total += (widths[i] = (float)(int)(ImGui::CalcTextSize(names[i]).x + room)) + gap * 2;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::SetNextWindowPos(ImVec2(at.x + Px(4), at.y - h - gap));
    ImGui::SetNextWindowSize(ImVec2(total, h));
    ImGui::Begin("##tabs", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRectFullScreen();
    float x = at.x + Px(4), y = at.y - h - gap;
    for (int i = 0; i < count; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("tab", ImVec2(widths[i], h))) *current = i;
        bool over = ImGui::IsItemHovered();
        ImGui::PopID();
        ImVec2 a(x, y), b(x + widths[i], y + h - gap);
        Frame(dl, a, b, 3, *current == i ? kGreen : kWhite, *current == i || over ? IM_COL32(100, 100, 100, 235) : kBack);
        Label(dl, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), kWhite, names[i]);
        x += widths[i] + gap * 2;
    }
    dl->PopClipRect();
    ImGui::End();
}

// One scrolling area at a time.
static float g_scrollTo = -1;
static ImVec2 g_scrollAt, g_scrollSize;
void BeginScroll(const char* id, float height) {
    g_scrollAt = ImGui::GetCursorScreenPos();
    g_scrollSize = ImVec2(ImGui::GetContentRegionAvail().x, height);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(Px(4), Px(4)));
    ImGui::BeginChild(id, ImVec2(g_scrollSize.x - Px(26), height), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
}
void EndScroll() {
    if (g_scrollTo >= 0) { ImGui::SetScrollY(g_scrollTo); g_scrollTo = -1; }
    float now = ImGui::GetScrollY(), max = ImGui::GetScrollMaxY(), view = ImGui::GetWindowHeight();
    ImGui::EndChild();
    if (max <= 0) return;
    ImVec2 keep = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cx = g_scrollAt.x + g_scrollSize.x - Px(7), top = g_scrollAt.y + Px(8), bottom = g_scrollAt.y + g_scrollSize.y - Px(8);
    auto button = [&](const char* id, float y, Direction d) {
        ImGui::SetCursorScreenPos(ImVec2(cx - Px(12), y - Px(12)));
        ImGui::InvisibleButton(id, ImVec2(Px(24), Px(24)));
        Arrow(dl, ImVec2(cx, y), d, ImGui::IsItemHovered() ? IM_COL32(200, 200, 200, 255) : kWhite);
        return ImGui::IsItemActive();
    };
    const float step = 600.0f * ImGui::GetIO().DeltaTime;
    if (button("##up", top, kUp)) g_scrollTo = now > step ? now - step : 0;
    if (button("##down", bottom, kDown)) g_scrollTo = now + step < max ? now + step : max;
    float t0 = top + Px(18), track = bottom - Px(18) - t0, thumb = track * view / (view + max);
    if (thumb < Px(30)) thumb = Px(30);
    float y = t0 + (track - thumb) * now / max;
    ImGui::SetCursorScreenPos(ImVec2(cx - Px(12), t0));
    ImGui::InvisibleButton("##track", ImVec2(Px(24), track));
    static float grab = 0;
    float mouse = ImGui::GetIO().MousePos.y;
    if (ImGui::IsItemActivated()) grab = mouse >= y && mouse < y + thumb ? mouse - y : thumb * 0.5f;
    if (ImGui::IsItemActive() && track > thumb) {
        float to = (mouse - grab - t0) / (track - thumb) * max;
        g_scrollTo = to < 0 ? 0 : to > max ? max : to;
    }
    const float k = Cfg().uiScale, len = thumb / k;
    const float r[2][4] = { {-4, 0, 4, len}, {-7, 3, 7, len - 3} };
    Rects(dl, ImVec2(cx, (float)(int)y), r, 2, k, kWhite);
    ImGui::SetCursorScreenPos(keep);
    ImGui::Dummy(ImVec2(0, 0));
}

bool BeginTip() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(Px(14), Px(12)));
    bool open = ImGui::BeginTooltip();
    ImGui::PopStyleVar();
    if (!open) return false;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
    dl->PushClipRectFullScreen();
    Frame(dl, a, ImVec2(a.x + s.x, a.y + s.y), 5, kWhite, IM_COL32(0, 0, 0, 215));
    dl->PopClipRect();
    return true;
}
void EndTip() { ImGui::EndTooltip(); }

// ---- rows ----
static ImVec2 g_rowMin, g_rowMax, g_rowEnd;  // last row and where its label ends

static void RowLabel(const char* label, float width) {
    ImVec2 p = ImGui::GetCursorScreenPos(), size = ImGui::CalcTextSize(label);
    const float h = Px(22);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float y = (float)(int)(p.y + (h - size.y) * 0.5f);
    dl->AddText(ImVec2(p.x, y), Col(kWhite), label);
    g_rowMin = p;
    g_rowMax = ImVec2(p.x + width, p.y + h);
    g_rowEnd = ImVec2(p.x + size.x, y);
}

static float ValueColumn(float width) { float c = Px(236); return c > width * 0.5f ? width * 0.5f : c; }

// Draws the row; returns how many steps to go (negative = left arrow). Holding speeds up.
static int Row(const char* label, const char* text, float* part = nullptr) {  // part: draws a bar and sets it where the mouse holds
    static ImGuiID held = 0;
    static double since = 0, next = 0;
    static float drag = 0;
    const float width = ImGui::GetContentRegionAvail().x, h = Px(22), col = ValueColumn(width), side = Px(26);
    ImVec2 p = ImGui::GetCursorScreenPos();
    RowLabel(label, width);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int steps = 0;
    double now = ImGui::GetTime();
    ImGui::PushID(label);
    for (int i = 0; i < 2; ++i) {
        float x = i ? p.x + width - side : p.x + width - col;
        ImGui::SetCursorScreenPos(ImVec2(x, p.y));
        ImGui::InvisibleButton(i ? "right" : "left", ImVec2(side, h));
        ImGuiID id = ImGui::GetItemID();
        int dir = i ? 1 : -1;
        if (ImGui::IsItemActivated()) { held = id; since = now; next = now + 0.4; steps = dir; }
        else if (ImGui::IsItemActive() && held == id && now >= next) {
            next = now + 0.05;
            steps = dir * (now - since > 3.0 ? 10 : now - since > 1.5 ? 4 : 1);
        }
        Arrow(dl, ImVec2(x + side * 0.5f, p.y + h * 0.5f), i ? kRight : kLeft, ImGui::IsItemHovered() ? IM_COL32(200, 200, 200, 255) : kWhite);
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x + width - col + side, p.y));
    ImGui::InvisibleButton("value", ImVec2(col - side * 2, h));  // drag sideways
    const float in = Px(4), x0 = p.x + width - col + side + in, x1 = p.x + width - side - in;
    if (part && ImGui::IsItemActive()) *part = ImClamp((ImGui::GetIO().MousePos.x - x0 - 6) / (x1 - x0 - 12), 0.0f, 1.0f);
    if (ImGui::IsItemActivated()) drag = 0;
    if (!part && ImGui::IsItemActive()) {
        drag += ImGui::GetIO().MouseDelta.x;
        int n = (int)(drag / Px(6));
        if (n) { steps += n; drag -= n * Px(6); }
    }
    if (part) Bar(dl, ImVec2(x0, p.y), ImVec2(x1, p.y + h), *part, kGreen, IM_COL32(20, 130, 40, 255), nullptr);
    Label(dl, ImVec2(p.x + width - col * 0.5f, p.y + h * 0.5f), kWhite, text);
    ImGui::PopID();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(width, h));
    return steps;
}

void Heading(const char* text) {
    if (ImGui::GetCursorPosY() > Px(12)) ImGui::Dummy(ImVec2(0, Px(6)));
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushStyleColor(ImGuiCol_Text, kCyan);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    g_rowMin = p;
    g_rowMax = ImGui::GetItemRectMax();
    g_rowEnd = ImVec2(g_rowMax.x, p.y);
}

void Text(ImU32 color, const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(buf);
    ImGui::PopStyleColor();
}

void Note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, kGrey);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

void Hint(const char* text) {
    ImGui::GetWindowDrawList()->AddText(ImVec2(g_rowEnd.x + Px(8), g_rowEnd.y), Col(kBlue), "?");
    ImVec2 max(g_rowEnd.x + Px(26), g_rowMax.y);
    if (!ImGui::IsWindowHovered() || !ImGui::IsMouseHoveringRect(g_rowMin, max)) return;
    if (!BeginTip()) return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    EndTip();
}

void Value(const char* label, const char* text) {
    const float width = ImGui::GetContentRegionAvail().x, h = Px(22), col = ValueColumn(width);
    ImVec2 p = ImGui::GetCursorScreenPos();
    RowLabel(label, width);
    Label(ImGui::GetWindowDrawList(), ImVec2(p.x + width - col * 0.5f, p.y + h * 0.5f), kBlue, text);
    ImGui::Dummy(ImVec2(width, h));
}

bool Choice(const char* label, int* value, const char* const* names, int count) {
    int v = *value < 0 ? 0 : *value >= count ? count - 1 : *value;
    int steps = Row(label, names[v]);
    if (!steps) return false;
    *value = (v + (steps > 0 ? 1 : count - 1)) % count;
    return true;
}

bool Toggle(const char* label, bool* value) {
    if (!Row(label, *value ? "Sim" : "Não")) return false;
    *value = !*value;
    return true;
}

bool Percent(const char* label, int* value, int step) {
    char text[16];
    snprintf(text, sizeof(text), "%d%%", *value);
    float part = *value / 100.0f, before = part;
    int steps = Row(label, text, &part), v = *value + steps * step;
    if (part != before) v = (int)(part * 100 / step + 0.5f) * step;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    if (v == *value) return false;
    *value = v;
    return true;
}

bool Int(const char* label, int* value, int min, int max, int step, const char* fmt) {
    char text[64];
    snprintf(text, sizeof(text), fmt, *value);
    int steps = Row(label, text);
    if (!steps) return false;
    int v = *value + steps * step;
    v = v < min ? min : v > max ? max : v;
    if (v == *value) return false;
    *value = v;
    return true;
}

bool IntOrOff(const char* label, int* value, int lowest, int max, int step, const char* fmt, const char* off) {
    char text[64];
    if (*value > 0) snprintf(text, sizeof(text), fmt, *value);
    else snprintf(text, sizeof(text), "%s", off);
    int steps = Row(label, text);
    if (!steps) return false;
    int v = *value <= 0 ? (steps > 0 ? lowest : 0) : *value + steps * step;
    if (v < lowest) v = 0;
    if (v > max) v = max;
    if (v == *value) return false;
    *value = v;
    return true;
}

bool Float(const char* label, float* value, float min, float max, float step, const char* fmt) {
    char text[64];
    snprintf(text, sizeof(text), fmt, *value);
    int steps = Row(label, text);
    if (!steps) return false;
    float at = *value / step;
    float v = (float)((int)(at + (at < 0 ? -0.5f : 0.5f)) + steps) * step;
    v = v < min ? min : v > max ? max : v;
    if (v == *value) return false;
    *value = v;
    return true;
}

bool Button(const char* label, ImVec2 size, bool panel) {
    const char* end = strstr(label, "##");
    std::string text(label, end ? (size_t)(end - label) : strlen(label));
    if (size.x <= 0) size.x = (float)(int)(ImGui::CalcTextSize(text.c_str()).x + Px(32));
    if (size.y <= 0) size.y = Px(42);
    bool hit = ImGui::InvisibleButton(label, size);
    bool over = ImGui::IsItemHovered(), down = over && ImGui::IsItemActive();
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (over) {
        ImU32 top = Col(down ? IM_COL32(72, 72, 72, 255) : IM_COL32(140, 140, 140, 255)), low = Col(down ? IM_COL32(110, 110, 110, 255) : IM_COL32(72, 72, 72, 255));
        const float t = Px(3);
        dl->AddRectFilledMultiColor(ImVec2(a.x + t, a.y + t), ImVec2(b.x - t, b.y - t), top, top, low, low);
    }
    if (panel) dl->PushClipRectFullScreen();
    Frame(dl, a, b, panel ? 5.0f : 0.0f, kWhite, panel && !over ? kBack : 0);
    if (panel) dl->PopClipRect();
    Label(dl, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), kWhite, text.c_str());
    return hit;
}

} // namespace ui

// Call after the last window and before ImGui::EndFrame.
void GameStyleFrames() {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    // The game's button sound (0x55) for clicks on our widgets.
    if (g.ActiveIdIsJustActivated && g.ActiveId && g.ActiveIdSource == ImGuiInputSource_Mouse && g.ActiveIdWindow &&
        g.ActiveId != g.ActiveIdWindow->MoveId) {
        void* gc = GameControllerPtr();
        typedef void(__thiscall * UiSound_t)(void* gc, int id);
        if (gc) ((UiSound_t)(0x484320 - 0x400000 + (ULONG_PTR)GetModuleHandleW(nullptr)))(gc, 0x55);
    }
}

// Black outline around bright text: every letter (a textured rectangle) gets eight black copies
// under it. Call after ImGui::Render.
void GameStyleOutline(ImDrawData* data) {
    if (!g_gameFont) return;
    static ImVector<ImDrawVert> vtx;
    static ImVector<ImDrawIdx> idx;
    const float d = 2.6f * (Cfg().uiScale < 1 ? 1 : Cfg().uiScale), e = d * 0.75f;
    const float ox[8] = { -d, d, 0, 0, -e, -e, e, e }, oy[8] = { 0, 0, -d, d, -e, e, -e, e };
    int total = 0, totalIdx = 0;
    for (ImDrawList* dl : data->CmdLists) {
        vtx.resize(0);
        idx.resize(0);
        for (ImDrawCmd& cmd : dl->CmdBuffer) {
            unsigned start = (unsigned)idx.Size;
            const ImDrawIdx* in = dl->IdxBuffer.Data + cmd.IdxOffset;
            const ImDrawVert* from = dl->VtxBuffer.Data + cmd.VtxOffset;
            if (cmd.UserCallback) continue;
            auto isLetter = [&](unsigned i) {
                if (i + 6 > cmd.ElemCount) return false;
                const ImDrawIdx* q = in + i;
                if (q[1] != q[0] + 1 || q[2] != q[0] + 2 || q[3] != q[0] || q[4] != q[2] || q[5] != q[0] + 3) return false;
                const ImDrawVert &a = from[q[0]], &c = from[q[2]];
                return a.uv.x != c.uv.x && a.uv.y != c.uv.y;
            };
            auto quad = [&](const ImDrawIdx* q, float x, float y, bool dark) {
                ImDrawIdx base = (ImDrawIdx)vtx.Size;
                for (int k = 0; k < 4; ++k) {
                    ImDrawVert v = from[q[0] + k];
                    v.pos.x += x; v.pos.y += y;
                    if (dark) v.col &= IM_COL32_A_MASK;
                    vtx.push_back(v);
                }
                for (int k = 0; k < 6; ++k) idx.push_back((ImDrawIdx)(base + (q[k] - q[0])));
            };
            for (unsigned i = 0; i < cmd.ElemCount;) {
                if (!isLetter(i)) {
                    for (int k = 0; k < 3; ++k) { idx.push_back((ImDrawIdx)vtx.Size); vtx.push_back(from[in[i + k]]); }
                    i += 3;
                    continue;
                }
                unsigned end = i;  // a whole run of letters: first every outline, then the letters
                while (isLetter(end)) end += 6;
                for (unsigned j = i; j < end; j += 6) {
                    ImU32 col = from[in[j]].col;
                    if ((col & 255) + ((col >> 8) & 255) + ((col >> 16) & 255) < 200) continue;  // dark text
                    for (int k = 0; k < 8; ++k) quad(in + j, ox[k], oy[k], true);
                }
                for (unsigned j = i; j < end; j += 6) quad(in + j, 0, 0, false);
                i = end;
            }
            cmd.IdxOffset = start;
            cmd.VtxOffset = 0;
            cmd.ElemCount = (unsigned)idx.Size - start;
        }
        dl->VtxBuffer = vtx;
        dl->IdxBuffer = idx;
        total += vtx.Size;
        totalIdx += idx.Size;
    }
    data->TotalVtxCount = total;
    data->TotalIdxCount = totalIdx;
}

} // namespace cwe
