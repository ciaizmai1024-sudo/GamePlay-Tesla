#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

/* Spawns a target executable passed as argv[1] (used for 32->64 and 64->32 tests). */
int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <child.exe>\n", argv[0]);
        return 2;
    }
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(argv[1], NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("{\"test\":\"spawn\",\"parent_bits\":%zu,\"child\":\"%s\",\"status\":\"FAIL\",\"err\":%lu}\n",
               sizeof(void *) * 8, argv[1], (unsigned long)GetLastError());
        return 1;
    }
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD exit_code = 999;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    printf("{\"test\":\"spawn\",\"parent_bits\":%zu,\"child\":\"%s\",\"exit_code\":%lu,\"status\":\"%s\"}\n",
           sizeof(void *) * 8, argv[1], (unsigned long)exit_code, exit_code == 0 ? "PASS" : "FAIL");
    fflush(stdout);
    return exit_code == 0 ? 0 : 1;
}
