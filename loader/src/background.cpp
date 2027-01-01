// Cube World Expanded - picture behind the start screens
//
// The game shows a live piece of world behind its menus. GameController draws that world and then
// calls 0x650980 (0x4BB07B) for the whole interface: logo, buttons, windows. In the menus we draw cwe\background.jpg (or .png) over the screen right before that call.
// Without the file, or with TitleBackground=0, the original background stays.
#include "gameapi.h"
#include <d3d9.h>
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"

namespace cwe {
using namespace game;

static IDirect3DDevice9* g_dev = nullptr;
static IDirect3DTexture9* g_picture = nullptr;  // managed: survives a device reset
static bool g_tried = false;
static float g_w = 0, g_h = 0;

static bool ReadPicture(const std::wstring& path, std::vector<unsigned char>* out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(f, nullptr), got = 0;
    bool ok = size != INVALID_FILE_SIZE && size > 0 && size < 64u << 20;
    if (ok) { out->resize(size); ok = ReadFile(f, out->data(), size, &got, nullptr) && got == size; }
    CloseHandle(f);
    return ok;
}

static void Load(IDirect3DDevice9* dev) {
    g_tried = true;
    std::vector<unsigned char> file;
    if (!ReadPicture(CweDir() + L"background.png", &file) && !ReadPicture(CweDir() + L"background.jpg", &file)) {
        Log("Fundo do menu: sem cwe\\background.jpg, fica o original");
        return;
    }
    int w = 0, h = 0, n = 0;
    unsigned char* rgba = stbi_load_from_memory(file.data(), (int)file.size(), &w, &h, &n, 4);
    if (!rgba) { Log("Fundo do menu: imagem ilegivel (%s)", stbi_failure_reason()); return; }
    D3DLOCKED_RECT r;
    if (SUCCEEDED(dev->CreateTexture(w, h, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &g_picture, nullptr)) && SUCCEEDED(g_picture->LockRect(0, &r, nullptr, 0))) {
        for (int y = 0; y < h; ++y) {
            auto to = (unsigned char*)r.pBits + y * r.Pitch;
            const unsigned char* from = rgba + (size_t)y * w * 4;
            for (int x = 0; x < w; ++x, to += 4, from += 4) { to[0] = from[2]; to[1] = from[1]; to[2] = from[0]; to[3] = 255; }
        }
        g_picture->UnlockRect(0);
        g_w = (float)w; g_h = (float)h;
        Log("Fundo do menu: imagem de %dx%d", w, h);
    } else {
        if (g_picture) { g_picture->Release(); g_picture = nullptr; }
        Log("Fundo do menu: a placa recusou uma textura de %dx%d", w, h);
    }
    stbi_image_free(rgba);
}

// The menu keeps a demonstration world with a player of its own, so the player says nothing. The
// screens do: title 0x874, characters 0x888, worlds 0x88C and the ones that follow them, against
// the interface of a game being played, 0x884. The options (0x880) open from both sides and keep
// what was there before.
static bool Shown(int offset) {
    typedef bool(__thiscall * Shown_t)(void* widget);
    void* widget = Field<void*>(Gc(), 0x800000 + offset);
    return widget && ((Shown_t)Addr(0x47FA10))(widget);
}
static bool InMenu() {
    static bool menu = true;
    static const int screens[] = { 0x874, 0x888, 0x88C, 0x890, 0x894, 0x898 };
    if (!Gc()) return menu;
    for (int s : screens) if (Shown(s)) return menu = true;
    if (Shown(0x884)) menu = false;
    return menu;
}

static void DrawPicture(IDirect3DDevice9* dev) {
    D3DVIEWPORT9 vp;
    if (FAILED(dev->GetViewport(&vp)) || !vp.Width || !vp.Height) return;
    // Fills the screen without stretching: what does not fit is cut on both sides.
    float su = 1, sv = 1, screen = (float)vp.Width / vp.Height, picture = g_w / g_h;
    if (screen > picture) sv = picture / screen; else su = screen / picture;
    float u0 = (1 - su) * 0.5f, v0 = (1 - sv) * 0.5f, x0 = vp.X - 0.5f, y0 = vp.Y - 0.5f, x1 = x0 + vp.Width, y1 = y0 + vp.Height;
    const float quad[4][6] = { { x0, y0, 0, 1, u0, v0 }, { x1, y0, 0, 1, u0 + su, v0 }, { x0, y1, 0, 1, u0, v0 + sv }, { x1, y1, 0, 1, u0 + su, v0 + sv } };
    IDirect3DStateBlock9* old = nullptr;
    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &old))) return;
    dev->SetPixelShader(nullptr);
    dev->SetVertexShader(nullptr);
    dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    dev->SetTexture(0, g_picture);
    static const DWORD states[][2] = { { D3DRS_ZENABLE, 0 }, { D3DRS_ZWRITEENABLE, 0 }, { D3DRS_ALPHABLENDENABLE, 0 }, { D3DRS_ALPHATESTENABLE, 0 },
        { D3DRS_STENCILENABLE, 0 }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, 0 }, { D3DRS_LIGHTING, 0 }, { D3DRS_SCISSORTESTENABLE, 0 },
        { D3DRS_SRGBWRITEENABLE, 0 }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_COLORWRITEENABLE, 0xF } };
    for (auto& s : states) dev->SetRenderState((D3DRENDERSTATETYPE)s[0], s[1]);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
    old->Apply();
    old->Release();
}

typedef void(__thiscall * DrawUi_t)(void* display);
static void __fastcall Hook_DrawUi(void* display, void* /*edx*/) {
    if (g_dev && Cfg().titleBackground && InMenu() && !CharacterCreationVisible()) {  // the character being created stands in the scene
        if (!g_tried) Load(g_dev);
        if (g_picture) DrawPicture(g_dev);
    }
    ((DrawUi_t)Addr(0x650980))(display);
}

void BackgroundOnDevice(IDirect3DDevice9* dev) {
    if (dev == g_dev) return;
    g_dev = dev;
    g_picture = nullptr;
    g_tried = false;
}

void InstallBackground() { Log("Fundo do menu: gancho=%s", PatchCallSite(0x4BB07B, 0x650980, (void*)Hook_DrawUi) ? "ok" : "FALHOU"); }

} // namespace cwe
