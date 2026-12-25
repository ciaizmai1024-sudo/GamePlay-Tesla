#ifndef GPT_D3D11_COMMON_H
#define GPT_D3D11_COMMON_H

#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int width;
    int height;
    int frames;
    double duration_s;
    int complexity;
    bool hidden;
    const char *label;
    const char *json_out;
} GptBenchOpts;

typedef struct {
    HWND hwnd;
    ID3D11Device *device;
    ID3D11DeviceContext *ctx;
    IDXGISwapChain *swap;
    ID3D11RenderTargetView *rtv;
    char adapter_name[256];
    unsigned int vendor_id;
    unsigned int device_id;
    uint64_t dedicated_vram_bytes;
    uint64_t shared_sysmem_bytes;
    D3D_FEATURE_LEVEL feature_level;
} GptD3D11;

static inline void gpt_parse_opts(int argc, char **argv, GptBenchOpts *o, const char *def_label) {
    memset(o, 0, sizeof(*o));
    o->width = 1280;
    o->height = 720;
    o->frames = 180;
    o->duration_s = 0.0;
    o->complexity = 4;
    o->label = def_label;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) o->width = atoi(argv[++i]);
        else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) o->height = atoi(argv[++i]);
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) o->frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "--duration") == 0 && i + 1 < argc) o->duration_s = atof(argv[++i]);
        else if (strcmp(argv[i], "--complexity") == 0 && i + 1 < argc) o->complexity = atoi(argv[++i]);
        else if (strcmp(argv[i], "--hidden") == 0) o->hidden = true;
        else if (strcmp(argv[i], "--json") == 0 && i + 1 < argc) o->json_out = argv[++i];
    }
    if (o->width < 64) o->width = 64;
    if (o->height < 64) o->height = 64;
    if (o->frames < 1) o->frames = 1;
    if (o->complexity < 1) o->complexity = 1;
}

static inline LRESULT CALLBACK gpt_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_DESTROY || msg == WM_CLOSE) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static inline HRESULT gpt_compile_shader(const char *src, const char *entry, const char *target, ID3DBlob **blob_out) {
    HMODULE mod = LoadLibraryA("d3dcompiler_47.dll");
    if (!mod) mod = LoadLibraryA("d3dcompiler_43.dll");
    if (!mod) return E_FAIL;
    typedef HRESULT (WINAPI *PFN_D3DCompile)(
        LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *,
        LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
    PFN_D3DCompile pCompile = (PFN_D3DCompile)(void *)GetProcAddress(mod, "D3DCompile");
    if (!pCompile) return E_FAIL;
    ID3DBlob *err = NULL;
    HRESULT hr = pCompile(src, strlen(src), NULL, NULL, NULL, entry, target, 0, 0, blob_out, &err);
    if (FAILED(hr) && err) {
        fprintf(stderr, "HLSL compile error (%s): %s\n", entry, (const char *)ID3D10Blob_GetBufferPointer(err));
        ID3D10Blob_Release(err);
    } else if (err) {
        ID3D10Blob_Release(err);
    }
    return hr;
}

static inline bool gpt_d3d11_init(GptD3D11 *g, const GptBenchOpts *o) {
    memset(g, 0, sizeof(*g));
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = gpt_wndproc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "GamePlayTeslaD3D11Class";
    RegisterClassA(&wc);

    RECT rc = { 0, 0, o->width, o->height };
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    g->hwnd = CreateWindowExA(0, wc.lpszClassName, o->label,
                              WS_OVERLAPPEDWINDOW | (o->hidden ? 0 : WS_VISIBLE),
                              CW_USEDEFAULT, CW_USEDEFAULT,
                              rc.right - rc.left, rc.bottom - rc.top,
                              NULL, NULL, wc.hInstance, NULL);
    if (!g->hwnd) {
        fprintf(stderr, "CreateWindowExA failed: %lu\n", (unsigned long)GetLastError());
        return false;
    }

    DXGI_SWAP_CHAIN_DESC sd;
    memset(&sd, 0, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = (UINT)o->width;
    sd.BufferDesc.Height = (UINT)o->height;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = g->hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0,
        levels, 3, D3D11_SDK_VERSION,
        &sd, &g->swap, &g->device, &g->feature_level, &g->ctx);
    if (FAILED(hr)) {
        fprintf(stderr, "D3D11CreateDeviceAndSwapChain failed: 0x%08lx\n", (unsigned long)hr);
        return false;
    }

    ID3D11Texture2D *bb = NULL;
    hr = IDXGISwapChain_GetBuffer(g->swap, 0, &IID_ID3D11Texture2D, (void **)&bb);
    if (FAILED(hr) || !bb) return false;
    hr = ID3D11Device_CreateRenderTargetView(g->device, (ID3D11Resource *)bb, NULL, &g->rtv);
    ID3D11Texture2D_Release(bb);
    if (FAILED(hr)) return false;

    IDXGIDevice *dxgi_dev = NULL;
    if (SUCCEEDED(ID3D11Device_QueryInterface(g->device, &IID_IDXGIDevice, (void **)&dxgi_dev)) && dxgi_dev) {
        IDXGIAdapter *ad = NULL;
        if (SUCCEEDED(IDXGIDevice_GetAdapter(dxgi_dev, &ad)) && ad) {
            DXGI_ADAPTER_DESC desc;
            memset(&desc, 0, sizeof(desc));
            if (SUCCEEDED(IDXGIAdapter_GetDesc(ad, &desc))) {
                WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1,
                                    g->adapter_name, sizeof(g->adapter_name), NULL, NULL);
                g->vendor_id = desc.VendorId;
                g->device_id = desc.DeviceId;
                g->dedicated_vram_bytes = (uint64_t)desc.DedicatedVideoMemory;
                g->shared_sysmem_bytes = (uint64_t)desc.SharedSystemMemory;
            }
            IDXGIAdapter_Release(ad);
        }
        IDXGIDevice_Release(dxgi_dev);
    }
    return true;
}

static inline void gpt_d3d11_shutdown(GptD3D11 *g) {
    if (g->rtv) ID3D11RenderTargetView_Release(g->rtv);
    if (g->swap) IDXGISwapChain_Release(g->swap);
    if (g->ctx) ID3D11DeviceContext_Release(g->ctx);
    if (g->device) ID3D11Device_Release(g->device);
    if (g->hwnd) DestroyWindow(g->hwnd);
}

static inline int gpt_cmp_double(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da > db) - (da < db);
}

static inline void gpt_emit_json(const GptD3D11 *g, const GptBenchOpts *o,
                                 const double *ft_ms, int count, double total_s,
                                 double shader_compile_ms) {
    double *sorted = (double *)malloc((size_t)count * sizeof(double));
    double sum_ms = 0.0;
    for (int i = 0; i < count; i++) {
        sorted[i] = ft_ms[i];
        sum_ms += ft_ms[i];
    }
    qsort(sorted, (size_t)count, sizeof(double), gpt_cmp_double);
    double avg_ms = count > 0 ? sum_ms / count : 0.0;
    double avg_fps = avg_ms > 0.0 ? 1000.0 / avg_ms : 0.0;
    int i95 = (int)((count - 1) * 0.95);
    int i99 = (int)((count - 1) * 0.99);
    double p95 = count > 0 ? sorted[i95] : 0.0;
    double p99 = count > 0 ? sorted[i99] : 0.0;
    /* 1% low FPS: average of slowest 1% frames */
    int slow_n = count / 100;
    if (slow_n < 1) slow_n = 1;
    double slow_sum = 0.0;
    for (int i = count - slow_n; i < count; i++) slow_sum += sorted[i];
    double low1_fps = slow_sum > 0.0 ? 1000.0 / (slow_sum / slow_n) : 0.0;
    free(sorted);

    FILE *fp = stdout;
    if (o->json_out) {
        FILE *f = fopen(o->json_out, "w");
        if (f) fp = f;
    }
    fprintf(fp, "{\n");
    fprintf(fp, "  \"test\": \"%s\",\n", o->label);
    fprintf(fp, "  \"width\": %d,\n", o->width);
    fprintf(fp, "  \"height\": %d,\n", o->height);
    fprintf(fp, "  \"frames\": %d,\n", count);
    fprintf(fp, "  \"elapsed_s\": %.3f,\n", total_s);
    fprintf(fp, "  \"shader_compile_ms\": %.3f,\n", shader_compile_ms);
    fprintf(fp, "  \"avg_fps\": %.2f,\n", avg_fps);
    fprintf(fp, "  \"low_1pct_fps\": %.2f,\n", low1_fps);
    fprintf(fp, "  \"avg_frame_ms\": %.3f,\n", avg_ms);
    fprintf(fp, "  \"p95_frame_ms\": %.3f,\n", p95);
    fprintf(fp, "  \"p99_frame_ms\": %.3f,\n", p99);
    fprintf(fp, "  \"adapter_name\": \"%s\",\n", g->adapter_name);
    fprintf(fp, "  \"vendor_id\": \"0x%04x\",\n", g->vendor_id);
    fprintf(fp, "  \"device_id\": \"0x%04x\",\n", g->device_id);
    fprintf(fp, "  \"is_amd\": %s,\n", g->vendor_id == 0x1002 ? "true" : "false");
    fprintf(fp, "  \"dedicated_vram_mib\": %.1f,\n", (double)g->dedicated_vram_bytes / (1024.0 * 1024.0));
    fprintf(fp, "  \"shared_sysmem_mib\": %.1f,\n", (double)g->shared_sysmem_bytes / (1024.0 * 1024.0));
    fprintf(fp, "  \"feature_level\": \"0x%x\",\n", (unsigned int)g->feature_level);
    fprintf(fp, "  \"status\": \"PASS\"\n");
    fprintf(fp, "}\n");
    if (fp != stdout) fclose(fp);
}

static inline double gpt_now_ms(LARGE_INTEGER freq) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / (double)freq.QuadPart;
}

static inline void gpt_pump_msgs(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

#endif
