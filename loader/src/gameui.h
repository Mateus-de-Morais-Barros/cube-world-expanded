// Cube World Expanded - controls that look like the game's (drawn over Dear ImGui)
//
// Measured on the game's own screens: 3 px white lines with black outside, corners cut in steps,
// black background at 67%, settings as "label  < value >" rows 30 px apart, buttons that turn into
// a grey gradient under the mouse, tabs with a green frame when selected.
#pragma once
#include "imgui.h"

namespace cwe { namespace ui {

const ImU32 kWhite = IM_COL32(255, 255, 255, 255), kCyan = IM_COL32(64, 255, 230, 255), kOrange = IM_COL32(255, 128, 0, 255),
            kRed = IM_COL32(255, 64, 64, 255), kBlue = IM_COL32(110, 170, 255, 255), kGrey = IM_COL32(165, 165, 175, 255),
            kGreen = IM_COL32(0, 255, 0, 255), kBack = IM_COL32(0, 0, 0, 171);

float Px(float v);  // pixels of the game's design, scaled by UiScale

void Frame(ImDrawList* dl, ImVec2 a, ImVec2 b, float cut, ImU32 line, ImU32 back);  // a, b = outside of the white line
void Label(ImDrawList* dl, ImVec2 centre, ImU32 color, const char* text, float size = 0);
void Bar(ImDrawList* dl, ImVec2 a, ImVec2 b, float part, ImU32 light, ImU32 dark, const char* text);
void Marker(ImDrawList* dl, ImVec2 centre, float half, ImU32 color, const char* text);
void Cursor(ImDrawList* dl, ImVec2 p);

// Window with the game's panel. Use End() even when it returns false.
bool Begin(const char* id, ImGuiWindowFlags flags = 0, ImU32 back = kBack);
void End();
bool CloseButton();                                       // x in the corner of the current panel
void Tabs(const char* const* names, int count, int* current);  // over the top edge of the current panel
void BeginScroll(const char* id, float height);
void EndScroll();
bool BeginTip();                                          // tooltip of the last item
void EndTip();

void Heading(const char* text);
void Text(ImU32 color, const char* fmt, ...);
void Note(const char* text);                              // grey, wrapped
void Hint(const char* text);                              // "?" after the last row, explained under the mouse
void Value(const char* label, const char* text);
bool Choice(const char* label, int* value, const char* const* names, int count);
bool Toggle(const char* label, bool* value);
bool Int(const char* label, int* value, int min, int max, int step, const char* fmt);
bool Percent(const char* label, int* value, int step);  // 0 to 100, a bar to drag
bool Float(const char* label, float* value, float min, float max, float step, const char* fmt);
// 0 = off (text), then lowest..max
bool IntOrOff(const char* label, int* value, int lowest, int max, int step, const char* fmt, const char* off);
bool Button(const char* label, ImVec2 size = ImVec2(0, 0), bool panel = false);

}} // namespace cwe::ui
