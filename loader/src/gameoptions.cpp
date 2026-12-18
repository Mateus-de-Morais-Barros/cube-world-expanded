// Cube World Expanded - overrides for the game's own options.cfg
//
// options.cfg is plain text, one "key value" per line, read once when the game starts
// (after this DLL is loaded). Keys found in Cube.exe: fullscreen, resolutionX,
// resolutionY, antiAliasing, renderDistance, soundVolume, musicVolume, cameraSpeed,
// cameraSmoothness, language, invertY, minTimeStep. Missing keys keep the game's
// defaults (renderDistance 50, minTimeStep 9 ms), and values are not clamped on load.
//
// The menu of the game only offers fixed steps. When cwe.ini sets a value, it is written
// to options.cfg here before the game reads it:
//   [Display] RenderDistance = 10..300 (%)   0 = keep the game's value
//   [Display] GameMaxFPS     = 30..500      0 = keep the game's value (minTimeStep = 1000/FPS)
#include "common.h"
#include <cstdio>
#include <cstdlib>

namespace cwe {

static std::string ReadText(const std::wstring& path, bool* exists) {
    *exists = false;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    *exists = true;
    DWORD size = GetFileSize(f, nullptr), got = 0;
    std::string s(size, '\0');
    ReadFile(f, &s[0], size, &got, nullptr);
    CloseHandle(f);
    s.resize(got);
    return s;
}

// Replaces the value of `key` (or appends the line) keeping every other line as is.
static void SetKey(std::string& text, const char* key, int value) {
    char line[64];
    snprintf(line, sizeof(line), "%s %d", key, value);
    size_t pos = 0, klen = strlen(key);
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        if (text.compare(pos, klen, key) == 0 && pos + klen < text.size() && (text[pos + klen] == ' ' || text[pos + klen] == '\t')) {
            size_t lineEnd = end;
            if (lineEnd > pos && text[lineEnd - 1] == '\r') --lineEnd;
            text.replace(pos, lineEnd - pos, line);
            return;
        }
        pos = end + 1;
    }
    if (!text.empty() && text.back() != '\n') text += "\n";
    text += line;
    text += "\n";
}

static int GetKey(const std::string& text, const char* key, int def) {
    size_t klen = strlen(key), pos = 0;
    while (pos < text.size()) {
        if (text.compare(pos, klen, key) == 0 && pos + klen < text.size() && text[pos + klen] == ' ')
            return atoi(text.c_str() + pos + klen + 1);
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) break;
        pos = end + 1;
    }
    return def;
}

void ApplyGameOptions() {
    const Config& c = Cfg();
    if (c.renderDistance <= 0 && c.gameMaxFps <= 0) return;
    std::wstring path = GameDir() + L"options.cfg";
    bool exists = false;
    std::string text = ReadText(path, &exists);
    std::string before = text;
    if (c.renderDistance > 0) {
        int v = c.renderDistance < 10 ? 10 : c.renderDistance > 300 ? 300 : c.renderDistance;
        Log("options.cfg: renderDistance %d -> %d", GetKey(text, "renderDistance", 50), v);
        SetKey(text, "renderDistance", v);
    }
    if (c.gameMaxFps > 0) {
        int fps = c.gameMaxFps < 30 ? 30 : c.gameMaxFps > 500 ? 500 : c.gameMaxFps;
        int step = 1000 / fps;
        if (step < 1) step = 1;
        Log("options.cfg: minTimeStep %d -> %d (ate %d FPS)", GetKey(text, "minTimeStep", 9), step, 1000 / step);
        SetKey(text, "minTimeStep", step);
    }
    if (text == before) return;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { Log("options.cfg: nao consegui gravar (%lu)", GetLastError()); return; }
    DWORD w;
    WriteFile(f, text.data(), (DWORD)text.size(), &w, nullptr);
    CloseHandle(f);
    Log("options.cfg %s", exists ? "atualizado" : "criado");
}

} // namespace cwe
