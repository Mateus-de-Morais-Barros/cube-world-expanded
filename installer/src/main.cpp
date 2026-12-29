// Cube World Expanded - installer
//
// Builds a modded copy of Cube World alpha from the player's own game files:
//   1. checks that the original Cube.exe is the supported version (MD5)
//   2. copies the game to a new folder (the original folder is never changed)
//   3. adds the loader (dinput8.dll), cwe.ini and the language packs
//   4. rebuilds data packs that have replacement assets (assets\overrides)
//   5. optional: DXVK (Direct3D 9 -> Vulkan) and a desktop shortcut
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdarg>
#include <cwchar>
#include <algorithm>
#include <map>
#include "util.h"
#include "cwdb.h"

#define CWE_VERSION L"0.4.0"
#define DXVK_VERSION L"3.2.1"

using util::Join;

struct KnownBuild { const wchar_t* md5; const wchar_t* name; };
static const KnownBuild kKnownBuilds[] = {
    { L"490c01cde31fbe00e7385ecabf6a0e43", L"Cube World Alpha (build de 20/07/2013)" },
};

// ---------------------------------------------------------------- console output
static bool g_console = false;
static std::wstring g_logText;  // everything printed, saved to cwe-install.log at the end

static void Print(const wchar_t* fmt, ...) {
    wchar_t buf[4096];
    va_list ap; va_start(ap, fmt);
    vswprintf(buf, 4096, fmt, ap);
    va_end(ap);
    g_logText += buf;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD n;
    if (g_console) WriteConsoleW(out, buf, (DWORD)wcslen(buf), &n, nullptr);
    else { std::string s = util::ToUtf8(buf); WriteFile(out, s.data(), (DWORD)s.size(), &n, nullptr); }
}

static void SetColor(WORD c) { if (g_console) SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), c); }
static void Step(int n, int total, const wchar_t* text) {
    SetColor(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    Print(L"\n[%d/%d] %ls\n", n, total, text);
    SetColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
}
static void Warn(const wchar_t* fmt, ...) {
    wchar_t buf[2048];
    va_list ap; va_start(ap, fmt); vswprintf(buf, 2048, fmt, ap); va_end(ap);
    SetColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    Print(L"  AVISO: %ls\n", buf);
    SetColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
}
static void Fail(const wchar_t* fmt, ...) {
    wchar_t buf[2048];
    va_list ap; va_start(ap, fmt); vswprintf(buf, 2048, fmt, ap); va_end(ap);
    SetColor(FOREGROUND_RED | FOREGROUND_INTENSITY);
    Print(L"\nERRO: %ls\n", buf);
    SetColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
}

static std::wstring ReadLine() {
    wchar_t buf[1024]; DWORD n = 0;
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (g_console) {
        if (!ReadConsoleW(in, buf, 1023, &n, nullptr)) return L"";
        buf[n] = 0;
        std::wstring s = buf;
        while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r')) s.pop_back();
        return s;
    }
    char c[1024]; DWORD got = 0;
    if (!ReadFile(in, c, 1023, &got, nullptr)) return L"";
    c[got] = 0;
    std::wstring s = util::FromUtf8(c);
    while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r')) s.pop_back();
    return s;
}

static std::wstring Ask(const wchar_t* question, const std::wstring& def) {
    Print(L"%ls", question);
    if (!def.empty()) Print(L" [%ls]", def.c_str());
    Print(L": ");
    std::wstring a = ReadLine();
    // Accept paths pasted with quotes (Explorer's "Copy as path").
    a.erase(0, a.find_first_not_of(L" \t\""));
    while (!a.empty() && (a.back() == L' ' || a.back() == L'"' || a.back() == L'\t')) a.pop_back();
    return a.empty() ? def : a;
}

static bool AskYesNo(const wchar_t* question, bool def) {
    std::wstring a = Ask(question, def ? L"S/n" : L"s/N");
    if (a == L"S/n") return true;
    if (a == L"s/N") return false;
    wchar_t c = (wchar_t)towlower(a[0]);
    return c == L's' || c == L'y';
}

// ---------------------------------------------------------------- options
struct Options {
    std::wstring game, dest, package;
    bool force = false, yes = false, dxvk = false, removeDxvk = false;
    bool shortcut = true, inPlace = false, launch = false;
    bool interactive = false;
};

static void Usage() {
    Print(L"Uso: cwe-install.exe [opções]\n"
          L"  --game <pasta>     pasta do Cube World alpha original\n"
          L"  --dest <pasta>     onde criar a versão modificada (padrão: \"Cube World Expanded\" ao lado da original)\n"
          L"  --in-place         instala na própria pasta do jogo (só adiciona arquivos)\n"
          L"  --dxvk             baixa e instala o DXVK " DXVK_VERSION L" (Direct3D 9 sobre Vulkan)\n"
          L"  --remove-dxvk      remove o DXVK da instalação\n"
          L"  --no-shortcut      não cria atalho na área de trabalho\n"
          L"  --launch           abre o jogo no final\n"
          L"  --force            continua mesmo se o Cube.exe for de outra versão\n"
          L"  --yes              não faz perguntas (usa os padrões)\n"
          L"  --package <pasta>  pasta com files\\ e assets\\ (padrão: pasta do instalador)\n"
          L"Sem opções, o instalador pergunta tudo passo a passo.\n");
}

static bool ParseArgs(int argc, wchar_t** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        auto next = [&](std::wstring& dst) { if (i + 1 >= argc) return false; dst = argv[++i]; return true; };
        if (a == L"--game") { if (!next(o.game)) return false; }
        else if (a == L"--dest") { if (!next(o.dest)) return false; }
        else if (a == L"--package") { if (!next(o.package)) return false; }
        else if (a == L"--force") o.force = true;
        else if (a == L"--yes" || a == L"-y") o.yes = true;
        else if (a == L"--dxvk") o.dxvk = true;
        else if (a == L"--remove-dxvk") o.removeDxvk = true;
        else if (a == L"--no-shortcut") o.shortcut = false;
        else if (a == L"--in-place") o.inPlace = true;
        else if (a == L"--launch") o.launch = true;
        else if (a == L"--help" || a == L"-h" || a == L"/?") { Usage(); exit(0); }
        else { Fail(L"opção desconhecida: %ls", a.c_str()); Usage(); return false; }
    }
    o.interactive = argc == 1;
    return true;
}

static std::wstring GuessGameDir() {
    std::vector<std::wstring> candidates = {
        Join(util::KnownFolder(CSIDL_PERSONAL), L"Cube World"),
        Join(util::Parent(util::ExeDir()), L"Cube World"),
        Join(util::KnownFolder(CSIDL_DESKTOPDIRECTORY), L"Cube World"),
        L"C:\\Games\\Cube World",
    };
    for (auto& c : candidates) if (util::FileExists(Join(c, L"Cube.exe"))) return c;
    return L"";
}

// Adds keys present in the default ini but missing in the user's ini; never changes existing values.
static int MergeIni(const std::wstring& defaults, const std::wstring& user) {
    std::vector<uint8_t> raw;
    if (!util::ReadFile(defaults, raw)) return 0;
    std::string text(raw.begin(), raw.end());
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF) text.erase(0, 3);
    std::wstring w = util::FromUtf8(text), section;
    int added = 0;
    size_t pos = 0;
    while (pos < w.size()) {
        size_t end = w.find(L'\n', pos);
        if (end == std::wstring::npos) end = w.size();
        std::wstring line = w.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
        if (line[0] == L'[') { section = line.substr(1, line.find(L']') - 1); continue; }
        size_t eq = line.find(L'=');
        if (eq == std::wstring::npos || section.empty()) continue;
        std::wstring key = line.substr(0, eq), val = line.substr(eq + 1);
        while (!key.empty() && key.back() == L' ') key.pop_back();
        while (!val.empty() && val[0] == L' ') val.erase(0, 1);
        wchar_t probe[8];
        GetPrivateProfileStringW(section.c_str(), key.c_str(), L"\x01", probe, 8, user.c_str());
        if (probe[0] == 1) { WritePrivateProfileStringW(section.c_str(), key.c_str(), val.c_str(), user.c_str()); ++added; }
    }
    return added;
}

static bool IsAssetName(const std::wstring& name) {
    std::wstring ext = name.substr(name.find_last_of(L'.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
    return ext == L"cub" || ext == L"wav" || ext == L"png" || ext == L"xml" || ext == L"ogg";
}

static bool InstallDxvk(const std::wstring& dest) {
    wchar_t sys[MAX_PATH], tmp[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    GetTempPathW(MAX_PATH, tmp);
    std::wstring work = Join(tmp, L"cwe-dxvk");
    util::MakeDirs(work);
    std::wstring archive = Join(work, L"dxvk.tar.gz");
    std::wstring url = L"https://github.com/doitsujin/dxvk/releases/download/v" DXVK_VERSION L"/dxvk-" DXVK_VERSION L".tar.gz";
    Print(L"  Baixando %ls\n", url.c_str());
    int rc = util::Run(L"\"" + Join(sys, L"curl.exe") + L"\" -L -f -s -S -o \"" + archive + L"\" \"" + url + L"\"");
    if (rc != 0) { Warn(L"download do DXVK falhou (curl retornou %d). Verifique a internet.", rc); return false; }
    rc = util::Run(L"\"" + Join(sys, L"tar.exe") + L"\" -xzf \"" + archive + L"\" -C \"" + work + L"\"");
    std::wstring dll = Join(work, L"dxvk-" DXVK_VERSION L"\\x32\\d3d9.dll");
    if (rc != 0 || !util::FileExists(dll)) { Warn(L"não consegui extrair o DXVK (tar retornou %d).", rc); return false; }
    if (!util::CopyFileTo(dll, Join(dest, L"d3d9.dll"), true)) { Warn(L"não consegui copiar d3d9.dll"); return false; }
    Print(L"  DXVK %ls instalado (d3d9.dll). Para voltar ao Direct3D normal: cwe-install --remove-dxvk, ou apague o d3d9.dll.\n", DXVK_VERSION);
    return true;
}

// Lets the 32-bit game use 4 GB instead of 2 (IMAGE_FILE_LARGE_ADDRESS_AWARE), only in the copy.
static bool AllowMoreMemory(const std::wstring& exe) {
    std::vector<uint8_t> d;
    if (!util::ReadFile(exe, d) || d.size() < 0x200) return false;
    uint32_t pe;
    memcpy(&pe, &d[0x3C], 4);
    if (pe > d.size() - 0x100 || memcmp(&d[pe], "PE\0\0", 4) != 0) return false;
    if (d[pe + 22] & 0x20) return true;  // already there
    d[pe + 22] |= 0x20;
    return util::WriteFile(exe, d);
}

int wmain(int argc, wchar_t** argv) {
    DWORD mode;
    g_console = GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) != 0;
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleTitleW(L"Cube World Expanded - instalador");

    Options o;
    if (!ParseArgs(argc, argv, o)) return 2;
    if (o.package.empty()) o.package = util::ExeDir();
    auto saveLog = [&]() {
        std::string text = util::ToUtf8(g_logText);
        std::vector<uint8_t> bytes(text.begin(), text.end());
        util::WriteFile(Join(util::ExeDir(), L"cwe-install.log"), bytes);
        if (!o.dest.empty() && util::DirExists(Join(o.dest, L"cwe"))) util::WriteFile(Join(o.dest, L"cwe\\install.log"), bytes);
    };
    auto finish = [&](int code) {
        saveLog();
        if (o.interactive) { Print(L"\nPressione Enter para sair."); ReadLine(); }
        return code;
    };

    SetColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    Print(L"Cube World Expanded %ls - instalador\n", CWE_VERSION);
    SetColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    Print(L"Cria uma cópia modificada do Cube World alpha. A pasta original não é alterada.\n");

    std::wstring loaderDll = Join(o.package, L"files\\dinput8.dll");
    if (!util::FileExists(loaderDll)) {
        Fail(L"não encontrei %ls.\nRode o instalador de dentro da pasta do pacote (a que tem files\\ e assets\\).", loaderDll.c_str());
        return finish(1);
    }

    // ------------------------------------------------------------ choose folders
    if (o.game.empty()) {
        std::wstring guess = GuessGameDir();
        if (o.yes) o.game = guess;
        else {
            Print(L"\nOnde está o Cube World alpha original? (pasta que tem o Cube.exe)\n");
            o.game = Ask(L"Pasta do jogo", guess);
        }
    }
    if (o.game.empty() || !util::FileExists(Join(o.game, L"Cube.exe"))) {
        Fail(L"não encontrei Cube.exe em \"%ls\".", o.game.c_str());
        return finish(1);
    }
    if (o.inPlace) o.dest = o.game;
    if (o.dest.empty()) {
        std::wstring def = Join(util::Parent(o.game), L"Cube World Expanded");
        o.dest = (o.yes || !o.interactive) ? def : Ask(L"Pasta da versão modificada", def);
    }
    {
        wchar_t a[MAX_PATH], b[MAX_PATH];
        GetFullPathNameW(o.game.c_str(), MAX_PATH, a, nullptr);
        GetFullPathNameW(o.dest.c_str(), MAX_PATH, b, nullptr);
        o.game = a; o.dest = b;
        if (!o.inPlace && _wcsicmp(a, b) == 0) {
            Fail(L"o destino é a própria pasta do jogo. Escolha outra pasta ou use --in-place.");
            return finish(1);
        }
    }
    if (o.interactive) {
        o.dxvk = AskYesNo(L"\nInstalar o DXVK? Troca o Direct3D 9 por Vulkan: costuma dar mais FPS em placas atuais (precisa de internet)", false);
        o.shortcut = AskYesNo(L"Criar atalho na área de trabalho?", true);
    }

    const int total = 6;
    // ------------------------------------------------------------ 1. verify
    Step(1, total, L"Conferindo o jogo original");
    std::wstring md5 = util::Md5File(Join(o.game, L"Cube.exe"));
    const wchar_t* buildName = nullptr;
    for (auto& k : kKnownBuilds) if (md5 == k.md5) buildName = k.name;
    Print(L"  Cube.exe MD5 %ls\n", md5.c_str());
    if (buildName) {
        Print(L"  Versão reconhecida: %ls\n", buildName);
    } else {
        Warn(L"esta versão do Cube.exe não é a testada. O Cube World Expanded foi feito para o alpha de 20/07/2013.");
        bool go = o.force || (o.interactive && AskYesNo(L"  Continuar mesmo assim?", false));
        if (!go) { Fail(L"instalação cancelada (use --force para ignorar)."); return finish(1); }
    }
    const wchar_t* required[] = { L"data1.db", L"data2.db", L"data3.db", L"data4.db" };
    for (auto r : required) {
        if (!util::FileExists(Join(o.game, r))) { Fail(L"falta o arquivo %ls na pasta do jogo.", r); return finish(1); }
    }

    // ------------------------------------------------------------ 2. copy
    bool updating = !o.inPlace && util::FileExists(Join(o.dest, L"Cube.exe"));
    Step(2, total, o.inPlace ? L"Instalando na própria pasta do jogo" :
                   updating ? L"Atualizando a instalação existente" : L"Copiando o jogo");
    Print(L"  Destino: %ls\n", o.dest.c_str());
    if (!o.inPlace) {
        int copied = 0, kept = 0;
        for (auto& e : util::ListTree(o.game)) {
            std::wstring from = Join(o.game, e.rel), to = Join(o.dest, e.rel);
            if (e.dir) { util::MakeDirs(to); continue; }
            // Saves in the modded copy belong to the player: never overwrite them on update.
            bool isSave = _wcsnicmp(e.rel.c_str(), L"Save\\", 5) == 0;
            bool exists = util::FileExists(to);
            if (exists && (isSave || util::FileSize(to) == util::FileSize(from))) { ++kept; continue; }
            if (!util::CopyFileTo(from, to, true)) { Fail(L"não consegui copiar %ls", e.rel.c_str()); return finish(1); }
            ++copied;
        }
        Print(L"  %d arquivos copiados, %d já estavam lá.\n", copied, kept);
    }

    // ------------------------------------------------------------ 3. loader
    Step(3, total, L"Instalando o carregador (dinput8.dll) e a configuração");
    std::wstring cweDir = Join(o.dest, L"cwe");
    util::MakeDirs(cweDir);
    if (!util::CopyFileTo(loaderDll, Join(o.dest, L"dinput8.dll"), true)) {
        Fail(L"não consegui copiar dinput8.dll. O jogo está aberto? Feche e tente de novo.");
        return finish(1);
    }
    if (!o.inPlace) {
        if (AllowMoreMemory(Join(o.dest, L"Cube.exe"))) Print(L"  Memória do jogo: até 4 GB (o original para em 2 GB).\n");
        else Warn(L"não consegui liberar 4 GB de memória no Cube.exe da cópia. O jogo continua com 2 GB.");
    }
    // The picture of the start screen, unless the player already put one there.
    if (!util::FileExists(Join(cweDir, L"background.jpg"))) util::CopyFileTo(Join(o.package, L"files\\background.jpg"), Join(cweDir, L"background.jpg"), false);
    std::wstring iniDefault = Join(o.package, L"files\\cwe.ini"), iniUser = Join(o.dest, L"cwe.ini");
    if (!util::FileExists(iniUser)) {
        util::CopyFileTo(iniDefault, iniUser, false);
        Print(L"  cwe.ini criado.\n");
    } else {
        int added = MergeIni(iniDefault, iniUser);
        Print(L"  cwe.ini mantido (%d opções novas adicionadas).\n", added);
    }

    // ------------------------------------------------------------ 4. assets overrides
    Step(4, total, L"Aplicando assets substituídos (assets\\overrides)");
    std::wstring overrides = Join(o.package, L"assets\\overrides");
    int packs = 0;
    for (int n = 1; n <= 4; ++n) {
        wchar_t dbName[16]; swprintf(dbName, 16, L"data%d.db", n);
        wchar_t sub[16]; swprintf(sub, 16, L"data%d", n);
        std::wstring srcDir = Join(overrides, sub);
        std::wstring outDb = Join(cweDir, std::wstring(L"db\\") + dbName);
        std::vector<std::wstring> files;
        for (auto& f : util::ListDir(srcDir, false)) if (IsAssetName(f)) files.push_back(f);
        if (files.empty()) { DeleteFileW(outDb.c_str()); continue; }
        if (!util::CopyFileTo(Join(o.game, dbName), outDb, true)) { Fail(L"não consegui criar %ls", outDb.c_str()); return finish(1); }
        cwdb::Database db;
        if (!db.Open(outDb, true)) { Fail(L"não consegui abrir %ls", outDb.c_str()); return finish(1); }
        db.Begin();
        for (auto& f : files) {
            std::vector<uint8_t> data;
            util::ReadFile(Join(srcDir, f), data);
            if (!db.Put(util::ToUtf8(f), data)) Warn(L"falhou em %ls: %hs", f.c_str(), db.LastError().c_str());
        }
        db.Commit();
        Print(L"  %ls: %zu arquivos substituídos\n", dbName, files.size());
        ++packs;
    }
    if (!packs) Print(L"  Nenhum asset para substituir.\n");

    // ------------------------------------------------------------ 5. languages
    Step(5, total, L"Montando os idiomas");
    std::wstring langRoot = Join(o.package, L"assets\\lang");
    for (auto& lang : util::ListDir(langRoot, true)) {
        std::wstring src = Join(langRoot, lang), dst = Join(cweDir, L"lang\\" + lang);
        util::MakeDirs(dst);
        if (util::FileExists(Join(src, L"ui.txt"))) util::CopyFileTo(Join(src, L"ui.txt"), Join(dst, L"ui.txt"), true);
        std::wstring dict = Join(src, L"dict.xml");
        if (util::FileExists(dict)) {
            std::wstring base = util::FileExists(Join(cweDir, L"db\\data4.db")) ? Join(cweDir, L"db\\data4.db") : Join(o.game, L"data4.db");
            std::wstring out = Join(dst, L"data4.db");
            std::vector<uint8_t> xml;
            util::ReadFile(dict, xml);
            cwdb::Database db;
            if (!util::CopyFileTo(base, out, true) || !db.Open(out, true) || !db.Put("dict_en.xml", xml)) {
                Warn(L"não consegui montar os textos de %ls: %hs", lang.c_str(), db.LastError().c_str());
                continue;
            }
        }
        Print(L"  %ls pronto\n", lang.c_str());
    }

    // ------------------------------------------------------------ 6. extras
    Step(6, total, L"Extras");
    if (o.removeDxvk) {
        if (DeleteFileW(Join(o.dest, L"d3d9.dll").c_str())) Print(L"  DXVK removido.\n");
        else Print(L"  DXVK não estava instalado.\n");
    } else if (o.dxvk) {
        InstallDxvk(o.dest);
    } else if (util::FileExists(Join(o.dest, L"d3d9.dll"))) {
        Print(L"  DXVK já instalado (mantido).\n");
    }
    if (o.shortcut && !o.inPlace) {
        std::wstring target = Join(o.dest, L"Cube.exe");
        std::wstring desk = Join(util::KnownFolder(CSIDL_DESKTOPDIRECTORY), L"Cube World Expanded.lnk");
        std::wstring start = Join(util::KnownFolder(CSIDL_PROGRAMS), L"Cube World Expanded.lnk");
        bool a = util::CreateShortcut(desk, target, o.dest, L"Cube World Expanded");
        bool b = util::CreateShortcut(start, target, o.dest, L"Cube World Expanded");
        if (a || b) Print(L"  Atalhos criados:%ls%ls\n", a ? L" área de trabalho" : L"", b ? L" menu Iniciar" : L"");
        else Warn(L"não consegui criar os atalhos.");
    }
    {
        std::string info = "Cube World Expanded " + util::ToUtf8(CWE_VERSION) + "\r\n"
                           "Jogo original: " + util::ToUtf8(o.game) + "\r\n"
                           "Cube.exe MD5: " + util::ToUtf8(md5) + "\r\n";
        util::WriteFile(Join(cweDir, L"install-info.txt"), std::vector<uint8_t>(info.begin(), info.end()));
    }

    SetColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    Print(L"\nPronto! Abra o jogo por %ls\\Cube.exe\n", o.dest.c_str());
    SetColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    Print(L"No jogo: F9 abre o menu do Cube World Expanded, F12 tira uma captura de tela.\n");
    Print(L"Para desinstalar, apague a pasta \"%ls\". O jogo original continua intacto.\n", o.dest.c_str());

    bool launch = o.launch || (o.interactive && AskYesNo(L"\nAbrir o jogo agora?", true));
    if (launch) ShellExecuteW(nullptr, L"open", Join(o.dest, L"Cube.exe").c_str(), nullptr, o.dest.c_str(), SW_SHOWNORMAL);
    if (o.interactive && launch) { saveLog(); return 0; }
    return finish(0);
}
