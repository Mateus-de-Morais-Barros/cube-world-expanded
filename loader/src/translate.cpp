// Cube World Expanded - interface translation
//
// Menu and HUD texts are UTF-16 literals inside Cube.exe. Every place in the code that
// uses one of them is listed in the executable's relocation table, so the translation
// works like this, before the game starts running:
//   1. read cwe\lang\<language>\ui.txt  ("English" = "Português" per line)
//   2. walk the relocation table; when an entry points at a listed English string,
//      point it at the translated copy instead.
// Cube.exe on disk is never modified. Names of creatures, items and places live in
// data4.db and are translated by files.cpp instead.
#include "common.h"
#include <unordered_map>

namespace cwe {

// Parses one "quoted" token with \n, \t, \" and \\ escapes. Returns false if malformed.
static bool ParseQuoted(const std::wstring& line, size_t& i, std::wstring& out) {
    while (i < line.size() && iswspace(line[i])) ++i;
    if (i >= line.size() || line[i] != L'"') return false;
    ++i;
    out.clear();
    while (i < line.size()) {
        wchar_t c = line[i++];
        if (c == L'"') return true;
        if (c == L'\\' && i < line.size()) {
            wchar_t e = line[i++];
            out += e == L'n' ? L'\n' : e == L't' ? L'\t' : e;
        } else {
            out += c;
        }
    }
    return false;
}

static bool LoadTable(const std::wstring& path, std::unordered_map<std::wstring, std::wstring>& table,
                      std::unordered_map<std::string, std::string>& ansi) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(f, nullptr), got = 0;
    std::string data(size, '\0');
    ReadFile(f, &data[0], size, &got, nullptr);
    CloseHandle(f);
    if (data.size() >= 3 && (unsigned char)data[0] == 0xEF) data.erase(0, 3);  // UTF-8 BOM
    std::wstring text = Widen(data);

    size_t pos = 0; int lineNo = 0, bad = 0;
    while (pos < text.size()) {
        size_t end = text.find(L'\n', pos);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = text.substr(pos, end - pos);
        pos = end + 1; ++lineNo;
        size_t i = 0;
        while (i < line.size() && iswspace(line[i])) ++i;
        if (i >= line.size() || line[i] == L'#') continue;
        // "ansi" lines translate 8-bit strings (e.g. "Male"/"Female" on the creation screen).
        bool isAnsi = line.compare(i, 5, L"ansi ") == 0;
        if (isAnsi) i += 5;
        std::wstring from, to;
        if (!ParseQuoted(line, i, from)) { ++bad; continue; }
        while (i < line.size() && (iswspace(line[i]) || line[i] == L'=')) ++i;
        if (!ParseQuoted(line, i, to)) { ++bad; Log("ui.txt linha %d invalida", lineNo); continue; }
        if (from.empty() || to.empty()) continue;
        if (isAnsi) {
            char a[512], b[512];
            BOOL lossy = FALSE;
            int na = WideCharToMultiByte(28591, 0, from.c_str(), -1, a, sizeof(a), nullptr, &lossy);
            int nb = WideCharToMultiByte(28591, 0, to.c_str(), -1, b, sizeof(b), nullptr, &lossy);
            if (na > 0 && nb > 0 && !lossy) ansi[a] = b;
        } else {
            table[from] = to;
        }
    }
    if (bad) Log("ui.txt: %d linhas ignoradas", bad);
    return true;
}

static std::wstring g_levelLabel = L"LVL ";
const std::wstring& LevelLabel() { return g_levelLabel; }

void ApplyTranslations() {
    const std::wstring& lang = Cfg().language;
    if (lang.empty() || lang == L"en") { Log("Traducao: desligada (idioma original)"); return; }
    std::unordered_map<std::wstring, std::wstring> table;
    std::unordered_map<std::string, std::string> ansi;
    std::wstring path = CweDir() + L"lang\\" + lang + L"\\ui.txt";
    if (!LoadTable(path, table, ansi)) { Log("Traducao: %s nao encontrado", Narrow(path).c_str()); return; }
    { auto l = table.find(L"LVL "); if (l != table.end()) g_levelLabel = l->second; }

    auto base = (BYTE*)GetModuleHandleW(nullptr);
    auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    BYTE *rdLo = nullptr, *rdHi = nullptr;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (memcmp(sec->Name, ".rdata", 6) == 0) {
            rdLo = base + sec->VirtualAddress;
            rdHi = rdLo + sec->Misc.VirtualSize;
        }
    }
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if (!rdLo || !dir.VirtualAddress) { Log("Traducao: tabela de relocacao nao encontrada"); return; }

    // Text section: some sites build a std::wstring with a length known at compile time
    // ("push <len>; push <string>; call assign"). That length byte is patched too.
    BYTE *txLo = nullptr, *txHi = nullptr;
    sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (memcmp(sec->Name, ".text", 5) == 0) { txLo = base + sec->VirtualAddress; txHi = txLo + sec->Misc.VirtualSize; }
    }

    // One translated copy per English string, kept for the whole session.
    struct Repl { const wchar_t* text; size_t oldLen, newLen; };
    std::unordered_map<const wchar_t*, Repl> replacement;
    int sites = 0, skipped = 0, ansiSites = 0;
    std::unordered_map<const char*, const char*> ansiRepl;  // 8-bit strings (only when listed as ansi)
    BYTE* p = base + dir.VirtualAddress;
    BYTE* end = p + dir.Size;
    while (p < end) {
        auto blk = (IMAGE_BASE_RELOCATION*)p;
        if (blk->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION)) break;
        int count = (blk->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
        auto entries = (WORD*)(blk + 1);
        for (int k = 0; k < count; ++k) {
            if ((entries[k] >> 12) != IMAGE_REL_BASED_HIGHLOW) continue;
            auto site = (const wchar_t**)(base + blk->VirtualAddress + (entries[k] & 0xFFF));
            const wchar_t* target = *site;
            if ((BYTE*)target < rdLo || (BYTE*)target >= rdHi) continue;

            auto ahit = ansiRepl.end();
            if (!ansi.empty() && (ahit = ansiRepl.find((const char*)target)) == ansiRepl.end()) {
                const char* repl = nullptr;
                const char* t8 = (const char*)target;
                size_t len = 0;
                while ((BYTE*)(t8 + len) < rdHi && t8[len] && len < 256) ++len;
                if (len > 0 && len < 256 && t8[len] == 0) {
                    auto a = ansi.find(std::string(t8, len));
                    if (a != ansi.end()) {
                        auto copy = (char*)HeapAlloc(GetProcessHeap(), 0, a->second.size() + 1);
                        memcpy(copy, a->second.c_str(), a->second.size() + 1);
                        repl = copy;
                    }
                }
                ahit = ansiRepl.emplace((const char*)target, repl).first;
            }
            if (ahit != ansiRepl.end() && ahit->second) {
                DWORD old;
                VirtualProtect(site, sizeof(void*), PAGE_EXECUTE_READWRITE, &old);
                *site = (const wchar_t*)ahit->second;
                VirtualProtect(site, sizeof(void*), old, &old);
                ++sites; ++ansiSites;
                continue;
            }

            if ((ULONG_PTR)target & 1) continue;  // UTF-16 strings are 2-byte aligned
            auto hit = replacement.find(target);
            if (hit == replacement.end()) {
                Repl r = { nullptr, 0, 0 };
                // Read the string carefully: stop at the end of .rdata or at 512 chars.
                size_t len = 0;
                while ((BYTE*)(target + len) + 1 < rdHi && target[len] && len < 512) ++len;
                if (len > 0 && len < 512 && target[len] == 0) {
                    auto t = table.find(std::wstring(target, len));
                    if (t != table.end()) {
                        size_t n = t->second.size() + 1;
                        auto copy = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, n * sizeof(wchar_t));
                        memcpy(copy, t->second.c_str(), n * sizeof(wchar_t));
                        r = { copy, len, n - 1 };
                    }
                }
                hit = replacement.emplace(target, r).first;
            }
            const Repl& r = hit->second;
            if (!r.text) continue;

            BYTE* code = (BYTE*)site;
            BYTE* lenByte = nullptr;
            if (code - 3 >= txLo && code < txHi && code[-1] == 0x68 && code[-3] == 0x6A && code[-2] == r.oldLen)
                lenByte = code - 2;  // push imm8 <len>; push imm32 <string>
            if (lenByte && r.newLen > 127) { ++skipped; continue; }  // does not fit in the instruction

            DWORD old;
            BYTE* lo = lenByte ? lenByte : code;
            VirtualProtect(lo, (code + 4) - lo, PAGE_EXECUTE_READWRITE, &old);
            if (lenByte) *lenByte = (BYTE)r.newLen;
            *site = r.text;
            VirtualProtect(lo, (code + 4) - lo, old, &old);
            ++sites;
        }
        p += blk->SizeOfBlock;
    }
    if (skipped) Log("Traducao: %d usos mantidos em ingles (texto longo demais para a instrucao)", skipped);
    int unique = 0;
    for (auto& kv : replacement) if (kv.second.text) ++unique;
    GetStats().translatedStrings = unique;
    for (auto& kv : ansiRepl) if (kv.second) ++unique;
    GetStats().translatedStrings = unique;
    Log("Traducao %s: %d textos (%d usos no codigo, %d de 8 bits) de %zu no arquivo", Narrow(lang).c_str(), unique, sites,
        ansiSites, table.size() + ansi.size());
}

} // namespace cwe
