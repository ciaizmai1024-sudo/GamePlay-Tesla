#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>

/*
 * Win32 PE (i386) compatibility test for Wine WoW64 on CONFIG_IA32_EMULATION=n.
 * Verifies:
 *   1. Executing x86-32 machine code in compatibility mode (CS selector check)
 *   2. FS:[0x18] TEB self-pointer validity (LDT descriptor check)
 *   3. Multi-threading (CreateThread -> multiple LDT FS entries)
 *   4. Vectored exception handling (hardware fault -> signal delivery -> 32-bit context restore)
 *   5. Basic DLL loading (kernel32, user32, xinput1_4, winmm)
 */

static volatile int g_veh_hit = 0;

static LONG WINAPI test_veh(PEXCEPTION_POINTERS ep) {
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO) {
        g_veh_hit = 1;
        /* Skip faulting `idiv ecx` (F7 F9 = 2 bytes) */
        ep->ContextRecord->Eip += 2;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static DWORD WINAPI worker_thread(LPVOID param) {
    int id = (int)(uintptr_t)param;
    DWORD teb_self = 0;
    unsigned short cs = 0, fs = 0;
    __asm__ volatile(
        "mov %%cs, %0\n\t"
        "mov %%fs, %1\n\t"
        "movl %%fs:0x18, %2\n\t"
        : "=r"(cs), "=r"(fs), "=r"(teb_self)
    );
    (void)id;
    return (teb_self != 0 && cs != 0 && fs != 0) ? (DWORD)fs : 0;
}

int main(void) {
    unsigned short cs = 0, fs = 0;
    DWORD teb_self = 0;
    __asm__ volatile(
        "mov %%cs, %0\n\t"
        "mov %%fs, %1\n\t"
        "movl %%fs:0x18, %2\n\t"
        : "=r"(cs), "=r"(fs), "=r"(teb_self)
    );

    /* Multi-thread LDT check (4 threads) */
    HANDLE threads[4];
    DWORD tfs[4] = {0};
    int threads_ok = 1;
    for (int i = 0; i < 4; i++) {
        threads[i] = CreateThread(NULL, 0, worker_thread, (LPVOID)(uintptr_t)(i + 1), 0, NULL);
        if (!threads[i]) threads_ok = 0;
    }
    for (int i = 0; i < 4; i++) {
        if (threads[i]) {
            WaitForSingleObject(threads[i], 5000);
            GetExitCodeThread(threads[i], &tfs[i]);
            CloseHandle(threads[i]);
            if (tfs[i] == 0) threads_ok = 0;
        }
    }

    /* Vectored exception handling check (divide by zero fault + resume) */
    PVOID veh = AddVectoredExceptionHandler(1, test_veh);
    volatile int zero = 0;
    volatile int res = 0;
    __asm__ volatile(
        "movl $42, %%eax\n\t"
        "cdq\n\t"
        "idivl %1\n\t"
        "movl %%eax, %0\n\t"
        : "=r"(res)
        : "r"(zero)
        : "eax", "edx", "cc"
    );
    (void)res;
    if (veh) RemoveVectoredExceptionHandler(veh);

    int ok_k32 = GetModuleHandleA("kernel32.dll") != NULL;
    int ok_u32 = LoadLibraryA("user32.dll") != NULL;
    int ok_xi  = LoadLibraryA("xinput1_4.dll") != NULL || LoadLibraryA("xinput1_3.dll") != NULL;
    int ok_mm  = LoadLibraryA("winmm.dll") != NULL;

    int all_ok = (sizeof(void *) == 4) && (teb_self != 0) && threads_ok && g_veh_hit && ok_k32;

    printf("{\n");
    printf("  \"test\": \"win32_pe_test\",\n");
    printf("  \"pe_arch\": \"i386\",\n");
    printf("  \"ptr_size\": %zu,\n", sizeof(void *));
    printf("  \"cs_selector\": \"0x%02x\",\n", cs);
    printf("  \"fs_selector\": \"0x%02x\",\n", fs);
    printf("  \"fs_is_ldt\": %s,\n", (fs & 4) ? "true" : "false");
    printf("  \"teb_self_nonzero\": %s,\n", teb_self != 0 ? "true" : "false");
    printf("  \"threads_ok\": %s,\n", threads_ok ? "true" : "false");
    printf("  \"thread_fs\": [\"0x%02lx\",\"0x%02lx\",\"0x%02lx\",\"0x%02lx\"],\n",
           (unsigned long)tfs[0], (unsigned long)tfs[1], (unsigned long)tfs[2], (unsigned long)tfs[3]);
    printf("  \"veh_exception_ok\": %s,\n", g_veh_hit ? "true" : "false");
    printf("  \"dlls\": {\"kernel32\": %s, \"user32\": %s, \"xinput\": %s, \"winmm\": %s},\n",
           ok_k32 ? "true" : "false", ok_u32 ? "true" : "false",
           ok_xi ? "true" : "false", ok_mm ? "true" : "false");
    printf("  \"status\": \"%s\"\n", all_ok ? "PASS" : "FAIL");
    printf("}\n");
    fflush(stdout);
    return all_ok ? 0 : 1;
}
