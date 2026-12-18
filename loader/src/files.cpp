// Cube World Expanded - data file redirection
//
// The game opens data1.db .. data4.db (SQLite, assets) through CreateFileW. When a
// replacement exists, the game reads that file instead, so the original files in the
// game folder are never changed:
//   cwe\lang\<language>\dataN.db   texts for the selected language (data4.db)
//   cwe\db\dataN.db                packs rebuilt by the installer from assets\overrides
#include "common.h"
#include <cwctype>

namespace cwe {

typedef HANDLE(WINAPI* CreateFileW_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static CreateFileW_t o_CreateFileW;

static bool Exists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool IsDataDb(const std::wstring& name) {
    // data1.db .. data9.db
    return name.size() == 8 && name.compare(0, 4, L"data") == 0 && iswdigit(name[4]) && name.compare(5, 3, L".db") == 0;
}

static std::wstring Redirect(LPCWSTR path) {
    if (!path) return {};
    std::wstring p = path;
    size_t slash = p.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? p : p.substr(slash + 1);
    for (auto& ch : name) ch = (wchar_t)towlower(ch);
    if (!IsDataDb(name)) return {};
    const std::wstring& lang = Cfg().language;
    if (!lang.empty() && lang != L"en") {
        std::wstring l = CweDir() + L"lang\\" + lang + L"\\" + name;
        if (Exists(l)) return l;
    }
    std::wstring o = CweDir() + L"db\\" + name;
    if (Exists(o)) return o;
    return {};
}

static HANDLE WINAPI Hook_CreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa,
                                      DWORD disp, DWORD flags, HANDLE tmpl) {
    std::wstring r = Redirect(path);
    if (!r.empty()) {
        HANDLE h = o_CreateFileW(r.c_str(), access, share, sa, disp, flags, tmpl);
        if (h != INVALID_HANDLE_VALUE) {
            GetStats().redirectedFiles++;
            Log("Arquivo redirecionado: %s -> %s", Narrow(path).c_str(), Narrow(r).c_str());
            return h;
        }
        Log("Redirecionamento falhou (%lu), usando o original: %s", GetLastError(), Narrow(r).c_str());
    }
    return o_CreateFileW(path, access, share, sa, disp, flags, tmpl);
}

void InstallFileRedirects() {
    o_CreateFileW = (CreateFileW_t)HookIAT(GetModuleHandleW(nullptr), "KERNEL32.dll", "CreateFileW", (void*)Hook_CreateFileW);
    if (!o_CreateFileW) { o_CreateFileW = CreateFileW; Log("Hook CreateFileW: FALHOU"); }
    else Log("Hook CreateFileW: ok");
}

} // namespace cwe
