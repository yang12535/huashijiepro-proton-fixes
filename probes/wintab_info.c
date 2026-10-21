/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <windows.h>
#include <stdio.h>

typedef UINT (WINAPI *WTINFO)(UINT, UINT, LPVOID);
typedef struct { LONG minimum, maximum; UINT units; DWORD resolution; } AXIS_INFO;

int main(void) {
    GetDesktopWindow();
    HMODULE library = LoadLibraryW(L"wintab32.dll");
    if (!library) { printf("LOAD_FAILED %lu\n", GetLastError()); return 1; }
    WTINFO info = (WTINFO)GetProcAddress(library, "WTInfoW");
    if (!info) return 2;
    UINT devices = 0, cursors = 0;
    UINT general = info(0, 0, NULL);
    UINT device_result = info(1, 4, &devices);
    info(1, 5, &cursors);
    printf("WTINFO general=%u device_result=%u devices=%u cursors=%u\n",
           general, device_result, devices, cursors);
    for (UINT i = 0; i < devices; ++i) {
        WCHAR name[512] = {0}; char utf8[2048] = {0};
        AXIS_INFO pressure = {0};
        info(100+i, 1, name);
        WideCharToMultiByte(CP_UTF8, 0, name, -1, utf8, sizeof(utf8), NULL, NULL);
        UINT result = info(100+i, 15, &pressure);
        printf("DEVICE %u name=%s pressure_result=%u pressure_min=%ld pressure_max=%ld\n",
               i, utf8, result, pressure.minimum, pressure.maximum);
    }
    FreeLibrary(library);
    return 0;
}
