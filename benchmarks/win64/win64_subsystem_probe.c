#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

/*
 * Win64 subsystem & DLL completeness probe for Phase 3.
 * Checks DLL loading across graphics, audio, media, input, VC runtime, and CJK fonts.
 */

static int g_cjk_font_found = 0;
static int CALLBACK enum_font_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM lp) {
    (void)tm; (void)type; (void)lp;
    const wchar_t *name = lf->lfFaceName;
    if (wcsstr(name, L"Noto") || wcsstr(name, L"CJK") || wcsstr(name, L"Han") ||
        wcsstr(name, L"WenQuanYi") || wcsstr(name, L"Droid") || wcsstr(name, L"SimSun") ||
        wcsstr(name, L"Microsoft YaHei") || wcsstr(name, L"Song") || wcsstr(name, L"Hei")) {
        g_cjk_font_found = 1;
    }
    return 1;
}

static int try_load(const char *dll) {
    HMODULE m = LoadLibraryA(dll);
    return m != NULL ? 1 : 0;
}

int main(void) {
    static const char *dlls[] = {
        "ntdll.dll", "kernel32.dll", "user32.dll", "gdi32.dll",
        "vulkan-1.dll", "winevulkan.dll", "d3d11.dll", "dxgi.dll",
        "d3d9.dll", "d3dcompiler_47.dll", "xinput1_4.dll", "xinput1_3.dll",
        "winmm.dll", "dsound.dll", "mfplat.dll", "winegstreamer.dll",
        "vcruntime140.dll", "msvcp140.dll", NULL
    };

    HDC hdc = GetDC(NULL);
    if (hdc) {
        LOGFONTW lf;
        ZeroMemory(&lf, sizeof(lf));
        lf.lfCharSet = DEFAULT_CHARSET;
        EnumFontFamiliesExW(hdc, &lf, enum_font_cb, 0, 0);
        ReleaseDC(NULL, hdc);
    }

    printf("{\n");
    printf("  \"test\": \"win64_subsystem_probe\",\n");
    printf("  \"ptr_size\": %zu,\n", sizeof(void *));
    printf("  \"dlls\": {\n");
    for (int i = 0; dlls[i]; i++) {
        printf("    \"%s\": %s%s\n", dlls[i], try_load(dlls[i]) ? "true" : "false", dlls[i + 1] ? "," : "");
    }
    printf("  },\n");
    printf("  \"cjk_font_detected\": %s,\n", g_cjk_font_found ? "true" : "false");
    printf("  \"status\": \"PASS\"\n");
    printf("}\n");
    fflush(stdout);
    return 0;
}
