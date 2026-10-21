/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <windows.h>
#include <stdio.h>
#define DECL_WINELIB_TYPE_AW(type) typedef type##W type;
#include "wintab.h"
#define PACKETDATA (PK_X | PK_Y | PK_BUTTONS | PK_NORMAL_PRESSURE | PK_CURSOR)
#define PACKETMODE 0
#include "pktdef.h"

static UINT (WINAPI *info_fn)(UINT, UINT, LPVOID);
static HCTX (WINAPI *open_fn)(HWND, LPLOGCONTEXTW, BOOL);
static BOOL (WINAPI *close_fn)(HCTX);
static BOOL (WINAPI *packet_fn)(HCTX, UINT, LPVOID);
static int (WINAPI *packets_get_fn)(HCTX, int, LPVOID);
static HWND main_window, message_window;
static HCTX context;
static unsigned mode = 1, samples = 0, maximum = 0, pressure = 0;

static void set_mode(unsigned next) {
    if (context) close_fn(context);
    context = NULL; mode = next; samples = maximum = pressure = 0;
    LOGCONTEXTW lc = {0};
    info_fn(WTI_DEFSYSCTX, 0, &lc);
    lc.lcOptions |= CXO_MESSAGES | CXO_CSRMESSAGES;
    lc.lcPktData = PACKETDATA; lc.lcPktMode = 0; lc.lcMoveMask = PACKETDATA;
    lc.lcBtnUpMask = lc.lcBtnDnMask;
    context = open_fn(mode == 1 ? message_window : main_window, &lc, TRUE);
    printf("MODE %u owner=%p context=%p\n", mode,
           mode == 1 ? message_window : main_window, context); fflush(stdout);
    InvalidateRect(main_window, NULL, TRUE);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WT_PACKET && context) {
        PACKET packet = {0};
        BOOL received = packet_fn ? packet_fn((HCTX)lp, (UINT)wp, &packet)
                                  : packets_get_fn(context, 1, &packet) == 1;
        if (received) {
            pressure = packet.pkNormalPressure; ++samples;
            if (pressure > maximum) maximum = pressure;
            if (samples == 1 || samples % 50 == 0)
                printf("PACKET mode=%u samples=%u pressure=%u max=%u\n", mode, samples, pressure, maximum);
            fflush(stdout); InvalidateRect(main_window, NULL, TRUE);
        }
        return 0;
    }
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == '1' || wp == '2') set_mode((unsigned)(wp-'0'));
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == 1 || LOWORD(wp) == 2) set_mode(LOWORD(wp));
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
        WCHAR text[300];
        swprintf(text, 300, L"Mode %u: %ls\n\nWinTab context: %ls\nPackets: %u\nCurrent pressure: %u / 65535\nMaximum pressure: %u\n\nMove and press the pen inside this window.",
                 mode, mode == 1 ? L"Message-only window (Qt pattern)" : L"Normal window",
                 context ? L"opened" : L"FAILED", samples, pressure, maximum);
        RECT rect = {25, 75, 610, 330};
        SetBkMode(dc, TRANSPARENT); DrawTextW(dc, text, -1, &rect, DT_LEFT);
        EndPaint(hwnd, &ps); return 0;
    }
    case WM_DESTROY:
        if (hwnd == main_window) {
            if (context) close_fn(context);
            printf("SUMMARY mode=%u samples=%u maximum=%u\n", mode, samples, maximum); fflush(stdout);
            PostQuitMessage(0);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int main(void) {
    HMODULE library = LoadLibraryW(L"wintab32.dll");
    if (!library) return 1;
    info_fn = (void*)GetProcAddress(library, "WTInfoW");
    open_fn = (void*)GetProcAddress(library, "WTOpenW");
    close_fn = (void*)GetProcAddress(library, "WTClose");
    packet_fn = (void*)GetProcAddress(library, "WTPacket");
    packets_get_fn = (void*)GetProcAddress(library, "WTPacketsGet");
    if (!info_fn || !open_fn || !close_fn || (!packet_fn && !packets_get_fn)) return 2;
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = window_proc; wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"CodexWinTabProbe"; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512)); RegisterClassW(&wc);
    main_window = CreateWindowExW(0, wc.lpszClassName, L"WinTab pressure comparison",
        WS_OVERLAPPEDWINDOW, 120, 180, 650, 400, NULL, NULL, wc.hInstance, NULL);
    message_window = CreateWindowExW(0, wc.lpszClassName, L"MessageOnlyPressureProbe",
        0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);
    CreateWindowW(L"BUTTON", L"1: Message-only (Qt)", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        25, 20, 250, 35, main_window, (HMENU)1, wc.hInstance, NULL);
    CreateWindowW(L"BUTTON", L"2: Normal window", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
        300, 20, 250, 35, main_window, (HMENU)2, wc.hInstance, NULL);
    ShowWindow(main_window, SW_SHOW); UpdateWindow(main_window); set_mode(1);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
