#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>

int main(void) {
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);

    const char *arch = "unknown";
    if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64) arch = "x86_64";
    else if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL) arch = "x86";

    printf("{\n");
    printf("  \"test\": \"win64_hello\",\n");
    printf("  \"pe_arch\": \"x86_64\",\n");
    printf("  \"ptr_size\": %zu,\n", sizeof(void *));
    printf("  \"native_arch\": \"%s\",\n", arch);
    printf("  \"processors\": %lu,\n", (unsigned long)si.dwNumberOfProcessors);
    printf("  \"total_phys_mib\": %llu,\n", (unsigned long long)(ms.ullTotalPhys / (1024ULL * 1024ULL)));
    printf("  \"pid\": %lu,\n", (unsigned long)GetCurrentProcessId());
    printf("  \"status\": \"PASS\"\n");
    printf("}\n");
    fflush(stdout);
    return 0;
}
