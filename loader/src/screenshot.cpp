// Cube World Expanded - screenshots (F12 by default) saved as PNG in the Screenshots folder
#include "common.h"
#include <d3d9.h>
#include <shellapi.h>
#include <cstdio>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"

namespace cwe {

static std::wstring ShotDir() { return GameDir() + L"Screenshots\\"; }

void ScreenshotsOpenFolder() {
    CreateDirectoryW(ShotDir().c_str(), nullptr);
    ShellExecuteW(nullptr, L"open", ShotDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

struct ShotJob { std::wstring path; int w, h; std::vector<unsigned char> rgba; };

static void WriteToHandle(void* ctx, void* data, int size) {
    DWORD written;
    WriteFile((HANDLE)ctx, data, (DWORD)size, &written, nullptr);
}

// PNG compression is slow; do it off the render thread.
static DWORD WINAPI EncodeThread(LPVOID p) {
    ShotJob* job = (ShotJob*)p;
    HANDLE f = CreateFileW(job->path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        stbi_write_png_to_func(WriteToHandle, f, job->w, job->h, 4, job->rgba.data(), job->w * 4);
        CloseHandle(f);
        Log("Captura salva: %s", Narrow(job->path).c_str());
    } else {
        Log("Captura: nao consegui criar %s", Narrow(job->path).c_str());
    }
    delete job;
    return 0;
}

void TakeScreenshot(IDirect3DDevice9* dev) {
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) { OverlaySetStatus("Captura falhou (sem back buffer)"); return; }
    D3DSURFACE_DESC d;
    bb->GetDesc(&d);
    if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8) {
        bb->Release();
        OverlaySetStatus("Captura: formato de imagem não suportado");
        return;
    }
    IDirect3DSurface9* src = bb;
    IDirect3DSurface9* resolved = nullptr;
    if (d.MultiSampleType != D3DMULTISAMPLE_NONE) {
        // A multisampled back buffer has to be resolved before it can be read.
        if (SUCCEEDED(dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr)) &&
            SUCCEEDED(dev->StretchRect(bb, nullptr, resolved, nullptr, D3DTEXF_NONE)))
            src = resolved;
    }
    IDirect3DSurface9* sys = nullptr;
    bool ok = SUCCEEDED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) &&
              SUCCEEDED(dev->GetRenderTargetData(src, sys));
    D3DLOCKED_RECT lr;
    if (ok && SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
        auto job = new ShotJob();
        job->w = (int)d.Width; job->h = (int)d.Height;
        job->rgba.resize((size_t)d.Width * d.Height * 4);
        for (UINT y = 0; y < d.Height; ++y) {
            const unsigned char* row = (const unsigned char*)lr.pBits + (size_t)y * lr.Pitch;
            unsigned char* out = &job->rgba[(size_t)y * d.Width * 4];
            for (UINT x = 0; x < d.Width; ++x) {  // BGRX -> RGBA
                out[x * 4 + 0] = row[x * 4 + 2];
                out[x * 4 + 1] = row[x * 4 + 1];
                out[x * 4 + 2] = row[x * 4 + 0];
                out[x * 4 + 3] = 255;
            }
        }
        sys->UnlockRect();

        CreateDirectoryW(ShotDir().c_str(), nullptr);
        SYSTEMTIME st; GetLocalTime(&st);
        wchar_t name[96];
        swprintf(name, 96, L"CubeWorld_%04d-%02d-%02d_%02d-%02d-%02d-%03d.png",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        job->path = ShotDir() + name;
        lstrcpynA(GetStats().lastScreenshot, Narrow(name).c_str(), sizeof(GetStats().lastScreenshot));
        HANDLE t = CreateThread(nullptr, 0, EncodeThread, job, 0, nullptr);
        if (t) CloseHandle(t); else EncodeThread(job);
        char msg[160]; wsprintfA(msg, "Captura salva em Screenshots\\%s", Narrow(name).c_str());
        OverlaySetStatus(msg);
    } else {
        OverlaySetStatus("Captura falhou");
        Log("Captura falhou (GetRenderTargetData)");
    }
    if (sys) sys->Release();
    if (resolved) resolved->Release();
    bb->Release();
}

} // namespace cwe
