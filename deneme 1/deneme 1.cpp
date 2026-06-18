/*echo "# CLICKMAX-CLICKER" >> README.md
git init
git add README.md
git commit -m "first commit"
git branch -M main
git remote add origin https://github.com/ishakcarkci/CLICKMAX-CLICKER.git
git push -u origin main

 * ISAACKER v4.3 - Studio Max Edition
 * Modern compact UI + glow hover animations
 * Based on v4.2 — all original logic preserved
 */

#ifndef UNICODE
#  define UNICODE
#endif
#ifndef _UNICODE
#  define _UNICODE
#endif

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <vector>
#include <string>
#include <thread>
#include <atomic>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "Msimg32.lib")
#pragma comment(linker, "/SUBSYSTEM:WINDOWS")

 // --- Dimensions (compact) ---
#define WND_W  540
#define WND_H  300

// --- Neon Palette ---
#define CLR_BG          RGB(8,  10, 18)
#define CLR_PANEL       RGB(16, 20, 32)
#define CLR_CARD        RGB(22, 28, 44)
#define CLR_ACCENT      RGB(0, 210, 255)
#define CLR_ACCENT2     RGB(180, 80, 255)
#define CLR_GREEN       RGB(0,  255, 130)
#define CLR_BORDER      RGB(35, 45,  70)

// --- IDs ---
#define IDC_BTN_RECORD   101
#define IDC_BTN_PLAY     102
#define IDC_BTN_STOP     103
#define IDC_BTN_CLEAR    104
#define IDC_SPEED_SLIDER 107
#define IDC_LOOP_COUNT   110
#define IDC_STATUS_BAR   111
#define IDC_CHK_MOUSE    121
#define IDC_CHK_KEYBOARD 122
#define IDC_DELAY_CHECK  123
#define TIMER_BLINK      200
#define TIMER_HOVER      201

// --- Structures ---
enum EventType { EVT_MOUSE_MOVE, EVT_MOUSE_DOWN, EVT_MOUSE_UP, EVT_KEY_DOWN, EVT_KEY_UP, EVT_WHEEL };

struct MacroEvent {
    EventType type;
    DWORD     timestamp;
    int       x, y;
    int       button;
    DWORD     vkCode;
    int       wheelDelta;
    wchar_t   keyName[32];
};

// --- Globals ---
HWND g_hWnd, g_hSpeed, g_hLoopCount, g_hStatusBar;
HWND g_hBtnRecord, g_hBtnPlay, g_hBtnStop, g_hBtnClear;
HWND g_hChkMouse, g_hChkKeyboard, g_hDelayCheck;
HFONT g_hFontButtons, g_hFontHotkey, g_hFontUI, g_hFontTitle;

std::vector<MacroEvent> g_events;
std::atomic<bool> g_recording(false), g_playing(false);
HHOOK g_mouseHook = nullptr, g_kbHook = nullptr;
ULONGLONG g_recStart = 0;

float g_speedFactor = 1.0f;
bool  g_recordMouse = true, g_recordKeys = true, g_keepDelays = true;
int   g_snapLoops = 1;
bool  g_snapInfinite = false, g_blinkState = false;

// Per-button hover glow [0..255]
int  g_btnGlow[4] = {};
HWND g_btnHwnds[4];

// --- Helpers ---
static inline LONG PhysToAbsX(int x) {
    int vsLeft = GetSystemMetrics(SM_XVIRTUALSCREEN), vsWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    if (vsWidth <= 0) vsWidth = GetSystemMetrics(SM_CXSCREEN);
    return (LONG)(((double)(x - vsLeft) * 65535.0) / (vsWidth - 1));
}
static inline LONG PhysToAbsY(int y) {
    int vsTop = GetSystemMetrics(SM_YVIRTUALSCREEN), vsHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vsHeight <= 0) vsHeight = GetSystemMetrics(SM_CYSCREEN);
    return (LONG)(((double)(y - vsTop) * 65535.0) / (vsHeight - 1));
}

static inline COLORREF Lerp(COLORREF a, COLORREF b, int t255) {
    return RGB(
        GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t255 / 255,
        GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t255 / 255,
        GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t255 / 255
    );
}

void UpdateStatus(const wchar_t* msg) { SetWindowText(g_hStatusBar, msg); }

// --- Hooks ---
LRESULT CALLBACK MouseHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode >= 0 && g_recording) {
        MSLLHOOKSTRUCT* ms = (MSLLHOOKSTRUCT*)lParam;
        MacroEvent e = {}; e.timestamp = (DWORD)(GetTickCount64() - g_recStart); e.x = ms->pt.x; e.y = ms->pt.y;
        bool add = false;
        switch (wParam) {
        case WM_MOUSEMOVE:   if (g_recordMouse) { e.type = EVT_MOUSE_MOVE; add = true; } break;
        case WM_LBUTTONDOWN: if (g_recordMouse) { e.type = EVT_MOUSE_DOWN; e.button = 0; add = true; } break;
        case WM_LBUTTONUP:   if (g_recordMouse) { e.type = EVT_MOUSE_UP;   e.button = 0; add = true; } break;
        case WM_RBUTTONDOWN: if (g_recordMouse) { e.type = EVT_MOUSE_DOWN; e.button = 1; add = true; } break;
        case WM_RBUTTONUP:   if (g_recordMouse) { e.type = EVT_MOUSE_UP;   e.button = 1; add = true; } break;
        case WM_MOUSEWHEEL:  if (g_recordMouse) { e.type = EVT_WHEEL; e.wheelDelta = GET_WHEEL_DELTA_WPARAM(ms->mouseData); add = true; } break;
        }
        if (add) {
            static int lastMx = -1, lastMy = -1;
            if (e.type == EVT_MOUSE_MOVE) {
                if (abs(e.x - lastMx) < 3 && abs(e.y - lastMy) < 3) return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
                lastMx = e.x; lastMy = e.y;
            }
            g_events.push_back(e);
        }
    }
    return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
}

LRESULT CALLBACK KeyboardHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode >= 0 && g_recording && g_recordKeys) {
        KBDLLHOOKSTRUCT* kb = (KBDLLHOOKSTRUCT*)lParam;
        if (kb->vkCode == VK_F1 || kb->vkCode == VK_F2 || kb->vkCode == VK_F3 || kb->vkCode == VK_F4)
            return CallNextHookEx(g_kbHook, nCode, wParam, lParam);
        bool isStop = (kb->vkCode == 'S') && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000);
        if (!isStop) {
            MacroEvent e = {}; e.type = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) ? EVT_KEY_DOWN : EVT_KEY_UP;
            e.timestamp = (DWORD)(GetTickCount64() - g_recStart); e.vkCode = kb->vkCode; g_events.push_back(e);
        }
    }
    return CallNextHookEx(g_kbHook, nCode, wParam, lParam);
}

// --- Engine ---
void StartRecording() {
    if (g_playing) return;
    g_events.clear(); g_recStart = GetTickCount64(); g_recording = true;
    g_mouseHook = SetWindowsHookEx(WH_MOUSE_LL, MouseHookProc, nullptr, 0);
    g_kbHook = SetWindowsHookEx(WH_KEYBOARD_LL, KeyboardHookProc, nullptr, 0);
    SetTimer(g_hWnd, TIMER_BLINK, 500, nullptr);
    UpdateStatus(L"● Recording...  F3 to stop");
    InvalidateRect(g_hBtnRecord, NULL, FALSE);
}

void StopRecording() {
    if (!g_recording) return;
    g_recording = false;
    if (g_mouseHook) { UnhookWindowsHookEx(g_mouseHook); g_mouseHook = nullptr; }
    if (g_kbHook) { UnhookWindowsHookEx(g_kbHook);    g_kbHook = nullptr; }
    KillTimer(g_hWnd, TIMER_BLINK);
    wchar_t buf[128]; swprintf_s(buf, L"Stopped. %zu events captured.", g_events.size());
    UpdateStatus(buf);
    InvalidateRect(g_hBtnRecord, NULL, FALSE);
}

void PlaybackThread() {
    int totalLoops = g_snapInfinite ? 999999 : g_snapLoops;
    for (int pass = 0; pass < totalLoops && g_playing; pass++) {
        if (g_events.empty()) break;
        wchar_t statusBuf[128];
        swprintf_s(statusBuf, L"Playing Loop %d/%s  -  F3 to stop", pass + 1,
            g_snapInfinite ? L"\u221e" : std::to_wstring(g_snapLoops).c_str());
        UpdateStatus(statusBuf);
        DWORD prevTs = g_events[0].timestamp;
        for (size_t i = 0; i < g_events.size() && g_playing; i++) {
            const MacroEvent& e = g_events[i];
            if (g_keepDelays && i > 0) {
                DWORD delay = (DWORD)((e.timestamp - prevTs) / g_speedFactor);
                if (delay > 0) Sleep(delay);
            }
            prevTs = e.timestamp;
            INPUT inp = { 0 };
            switch (e.type) {
            case EVT_MOUSE_MOVE: case EVT_MOUSE_DOWN: case EVT_MOUSE_UP:
                inp.type = INPUT_MOUSE; inp.mi.dx = PhysToAbsX(e.x); inp.mi.dy = PhysToAbsY(e.y);
                inp.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
                if (e.type == EVT_MOUSE_MOVE)      inp.mi.dwFlags |= MOUSEEVENTF_MOVE;
                else if (e.type == EVT_MOUSE_DOWN) inp.mi.dwFlags |= (e.button == 0 ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_RIGHTDOWN);
                else if (e.type == EVT_MOUSE_UP)   inp.mi.dwFlags |= (e.button == 0 ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_RIGHTUP);
                break;
            case EVT_WHEEL:
                inp.type = INPUT_MOUSE; inp.mi.mouseData = (DWORD)e.wheelDelta; inp.mi.dwFlags = MOUSEEVENTF_WHEEL; break;
            case EVT_KEY_DOWN: case EVT_KEY_UP:
                inp.type = INPUT_KEYBOARD; inp.ki.wVk = (WORD)e.vkCode;
                if (e.type == EVT_KEY_UP) inp.ki.dwFlags = KEYEVENTF_KEYUP; break;
            }
            SendInput(1, &inp, sizeof(INPUT));
            if (GetAsyncKeyState(VK_F3) & 0x8000) { g_playing = false; break; }
        }
    }
    g_playing = false;
    UpdateStatus(L"Playback Complete.");
    InvalidateRect(g_hBtnPlay, NULL, FALSE);
}

void StartPlayback() {
    if (g_recording || g_events.empty()) { UpdateStatus(L"No events to play."); return; }
    wchar_t countBuf[16] = {}; GetWindowText(g_hLoopCount, countBuf, _countof(countBuf));
    int loops = _wtoi(countBuf);
    if (loops < 0) loops = 1; if (loops > 1000) loops = 1000;
    g_snapInfinite = (loops == 0); g_snapLoops = loops; g_playing = true;
    std::thread(PlaybackThread).detach();
    InvalidateRect(g_hBtnPlay, NULL, FALSE);
}

// -----------------------------------------------------------------------
// DrawModernButton — called from WM_DRAWITEM
//   Uses only solid GDI calls (no GradientFill alpha tricks).
//   Hover glow is painted as a filled rectangle in the button's accent
//   color, clipped to the button rect, at reduced brightness.
// -----------------------------------------------------------------------
void DrawModernButton(DRAWITEMSTRUCT* dis, int idx) {
    HDC  hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int  id = dis->CtlID;
    int  g = g_btnGlow[idx];          // 0-255

    // ---- Per-button color theme ----
    struct Theme { COLORREF dark, mid, lit, glow; const wchar_t* icon; const wchar_t* label; const wchar_t* key; };
    Theme themes[4] = {
        { RGB(90,15,15),   RGB(160,30,30),  RGB(255,70,70),   RGB(255,60,60),   L"\u25CF", L"REC",   L"F1" },
        { RGB(10,80,35),   RGB(25,140,60),  RGB(40,255,120),  RGB(30,240,110),  L"\u25B6", L"PLAY",  L"F2" },
        { RGB(30,35,55),   RGB(55,60,90),   RGB(160,170,220), RGB(100,120,255), L"\u25A0", L"STOP",  L"F3" },
        { RGB(90,70,10),   RGB(160,120,20), RGB(255,210,50),  RGB(240,190,30),  L"\u2716", L"CLEAR", L"F4" },
    };

    // Override REC colors when active/blinking
    if (id == IDC_BTN_RECORD && g_recording) {
        themes[0].mid = g_blinkState ? RGB(220, 40, 40) : RGB(140, 20, 20);
        themes[0].lit = g_blinkState ? RGB(255, 110, 110) : RGB(200, 50, 50);
    }
    if (id == IDC_BTN_PLAY && g_playing) {
        themes[1].mid = RGB(20, 170, 75);
        themes[1].lit = RGB(50, 255, 140);
    }

    Theme& th = themes[idx];

    // ---- Background: vertical gradient via GradientFill ----
    COLORREF topCol = Lerp(th.mid, th.lit, g);
    COLORREF botCol = Lerp(th.dark, th.mid, g / 2);

    TRIVERTEX vtx[2];
    vtx[0].x = rc.left;  vtx[0].y = rc.top;
    vtx[0].Red = (COLOR16)(GetRValue(topCol) << 8);
    vtx[0].Green = (COLOR16)(GetGValue(topCol) << 8);
    vtx[0].Blue = (COLOR16)(GetBValue(topCol) << 8);
    vtx[0].Alpha = 0;
    vtx[1].x = rc.right; vtx[1].y = rc.bottom;
    vtx[1].Red = (COLOR16)(GetRValue(botCol) << 8);
    vtx[1].Green = (COLOR16)(GetGValue(botCol) << 8);
    vtx[1].Blue = (COLOR16)(GetBValue(botCol) << 8);
    vtx[1].Alpha = 0;
    GRADIENT_RECT gr = { 0, 1 };
    GradientFill(hdc, vtx, 2, &gr, 1, GRADIENT_FILL_RECT_V);

    // ---- Shine: bright strip across top ~30% when hovered ----
    if (g > 10) {
        int shineH = (rc.bottom - rc.top) * 32 / 100;
        // Top half of shine: white-ish
        COLORREF sTop = Lerp(topCol, RGB(255, 255, 255), g * 60 / 255);
        COLORREF sMid = topCol;
        TRIVERTEX sv[2];
        sv[0].x = rc.left;  sv[0].y = rc.top;
        sv[0].Red = (COLOR16)(GetRValue(sTop) << 8);
        sv[0].Green = (COLOR16)(GetGValue(sTop) << 8);
        sv[0].Blue = (COLOR16)(GetBValue(sTop) << 8);
        sv[0].Alpha = 0;
        sv[1].x = rc.right; sv[1].y = rc.top + shineH;
        sv[1].Red = (COLOR16)(GetRValue(sMid) << 8);
        sv[1].Green = (COLOR16)(GetGValue(sMid) << 8);
        sv[1].Blue = (COLOR16)(GetBValue(sMid) << 8);
        sv[1].Alpha = 0;
        GRADIENT_RECT sgr = { 0, 1 };
        GradientFill(hdc, sv, 2, &sgr, 1, GRADIENT_FILL_RECT_V);
    }

    // ---- Outer border — color shifts toward glow color on hover ----
    COLORREF borderCol = Lerp(CLR_BORDER, th.glow, g);
    HPEN hBorder = CreatePen(PS_SOLID, 2, borderCol);
    SelectObject(hdc, hBorder);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    DeleteObject(hBorder);

    // ---- Top highlight line ----
    COLORREF hilite = Lerp(RGB(60, 70, 110), RGB(255, 255, 255), 40 + g * 80 / 255);
    HPEN hHi = CreatePen(PS_SOLID, 1, hilite);
    SelectObject(hdc, hHi);
    MoveToEx(hdc, rc.left + 2, rc.top + 1, NULL);
    LineTo(hdc, rc.right - 2, rc.top + 1);
    DeleteObject(hHi);

    // ---- Bottom shadow line ----
    HPEN hSh = CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
    SelectObject(hdc, hSh);
    MoveToEx(hdc, rc.left + 2, rc.bottom - 2, NULL);
    LineTo(hdc, rc.right - 2, rc.bottom - 2);
    DeleteObject(hSh);

    // ---- Glow halo: outer rectangle drawn on parent DC at btn edges ----
    // (we draw it inset-outward using pen color fading — no alpha needed)
    if (g > 30) {
        int rings = g * 3 / 255 + 1;  // 1-3 rings
        for (int r = 1; r <= rings; r++) {
            int fade = g / (r + 1);
            COLORREF rc2 = RGB(
                GetRValue(th.glow) * fade / 255,
                GetGValue(th.glow) * fade / 255,
                GetBValue(th.glow) * fade / 255
            );
            HPEN hGP = CreatePen(PS_SOLID, 1, rc2);
            SelectObject(hdc, hGP);
            Rectangle(hdc, rc.left - r, rc.top - r, rc.right + r, rc.bottom + r);
            DeleteObject(hGP);
        }
    }

    // ---- Text ----
    SetBkMode(hdc, TRANSPARENT);
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;

    COLORREF txtCol = Lerp(th.lit, RGB(255, 255, 255), g * 80 / 255);
    SetTextColor(hdc, txtCol);

    // Icon (upper 55%)
    RECT rcIcon = rc; rcIcon.bottom = rc.top + H * 55 / 100;
    SelectObject(hdc, g_hFontButtons);
    DrawText(hdc, th.icon, -1, &rcIcon, DT_CENTER | DT_BOTTOM | DT_SINGLELINE);

    // Label (middle band)
    RECT rcLabel = rc;
    rcLabel.top = rc.top + H * 54 / 100;
    rcLabel.bottom = rc.top + H * 78 / 100;
    SelectObject(hdc, g_hFontHotkey);
    SetTextColor(hdc, Lerp(th.lit, RGB(255, 255, 255), g * 60 / 255));
    DrawText(hdc, th.label, -1, &rcLabel, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Hotkey tag (bottom)
    RECT rcKey = rc; rcKey.top = rc.top + H * 76 / 100;
    COLORREF keyCol = Lerp(
        RGB(GetRValue(th.lit) / 3, GetGValue(th.lit) / 3, GetBValue(th.lit) / 3),
        th.lit, g * 180 / 255
    );
    SetTextColor(hdc, keyCol);
    DrawText(hdc, th.key, -1, &rcKey, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// -----------------------------------------------------------------------
// Window Procedure
// -----------------------------------------------------------------------
LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static HFONT hFontUI2;

    switch (msg) {
    case WM_CREATE: {
        RegisterHotKey(hWnd, 1, 0, VK_F1);
        RegisterHotKey(hWnd, 2, 0, VK_F2);
        RegisterHotKey(hWnd, 3, 0, VK_F3);
        RegisterHotKey(hWnd, 4, 0, VK_F4);

        g_hFontTitle = CreateFont(32, 0, 0, 0, FW_BLACK, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_hFontUI = CreateFont(20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_hFontButtons = CreateFont(28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_hFontHotkey = CreateFont(16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

        // --- 4 big buttons in a row ---
        int bw = 118, bh = 108, gap = 8, gx = 16, gy = 58;
        g_hBtnRecord = CreateWindow(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, gx, gy, bw, bh, hWnd, (HMENU)IDC_BTN_RECORD, NULL, NULL);
        g_hBtnPlay = CreateWindow(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, gx + bw + gap, gy, bw, bh, hWnd, (HMENU)IDC_BTN_PLAY, NULL, NULL);
        g_hBtnStop = CreateWindow(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, gx + (bw + gap) * 2, gy, bw, bh, hWnd, (HMENU)IDC_BTN_STOP, NULL, NULL);
        g_hBtnClear = CreateWindow(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, gx + (bw + gap) * 3, gy, bw, bh, hWnd, (HMENU)IDC_BTN_CLEAR, NULL, NULL);

        g_btnHwnds[0] = g_hBtnRecord;
        g_btnHwnds[1] = g_hBtnPlay;
        g_btnHwnds[2] = g_hBtnStop;
        g_btnHwnds[3] = g_hBtnClear;

        // Row 1: Speed slider  (y=176)
        int cy = gy + bh + 10;
        CreateWindow(L"STATIC", L"Speed:", WS_CHILD | WS_VISIBLE, 16, cy + 5, 64, 22, hWnd, NULL, NULL, NULL);
        g_hSpeed = CreateWindow(TRACKBAR_CLASS, L"", WS_CHILD | WS_VISIBLE | TBS_HORZ, 84, cy, 420, 30, hWnd, (HMENU)IDC_SPEED_SLIDER, NULL, NULL);
        SendMessage(g_hSpeed, TBM_SETRANGE, TRUE, MAKELPARAM(1, 200));
        SendMessage(g_hSpeed, TBM_SETPOS, TRUE, 100);

        // Row 2: Loops + checkboxes on same line  (y=212)
        cy += 34;
        CreateWindow(L"STATIC", L"Loops:", WS_CHILD | WS_VISIBLE, 16, cy + 4, 58, 22, hWnd, NULL, NULL, NULL);
        g_hLoopCount = CreateWindow(L"EDIT", L"1", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER | ES_CENTER, 78, cy, 52, 26, hWnd, (HMENU)IDC_LOOP_COUNT, NULL, NULL);
        g_hChkMouse = CreateWindow(L"BUTTON", L"Mouse", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 148, cy + 2, 80, 24, hWnd, (HMENU)IDC_CHK_MOUSE, NULL, NULL);
        g_hChkKeyboard = CreateWindow(L"BUTTON", L"Keyboard", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 234, cy + 2, 100, 24, hWnd, (HMENU)IDC_CHK_KEYBOARD, NULL, NULL);
        g_hDelayCheck = CreateWindow(L"BUTTON", L"Keep Delays", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 342, cy + 2, 150, 24, hWnd, (HMENU)IDC_DELAY_CHECK, NULL, NULL);
        SendMessage(g_hChkMouse, BM_SETCHECK, BST_CHECKED, 0);
        SendMessage(g_hChkKeyboard, BM_SETCHECK, BST_CHECKED, 0);
        SendMessage(g_hDelayCheck, BM_SETCHECK, BST_CHECKED, 0);

        // Status bar
        g_hStatusBar = CreateWindow(L"STATIC", L"Ready   F1:Rec  F2:Play  F3:Stop  F4:Clear",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 14, WND_H - 46, WND_W - 28, 34, hWnd, (HMENU)IDC_STATUS_BAR, NULL, NULL);

        // Apply fonts
        EnumChildWindows(hWnd, [](HWND hChild, LPARAM lParam) -> BOOL {
            wchar_t cls[64]; GetClassName(hChild, cls, 64);
            if (wcscmp(cls, L"Static") == 0 || wcscmp(cls, L"Button") == 0 || wcscmp(cls, L"Edit") == 0)
                SendMessage(hChild, WM_SETFONT, lParam, TRUE);
            return TRUE;
            }, (LPARAM)g_hFontUI);

        SetTimer(hWnd, TIMER_HOVER, 16, nullptr);
        return 0;
    }

    case WM_HOTKEY:
        if (wParam == 1) PostMessage(hWnd, WM_COMMAND, IDC_BTN_RECORD, 0);
        if (wParam == 2) PostMessage(hWnd, WM_COMMAND, IDC_BTN_PLAY, 0);
        if (wParam == 3) PostMessage(hWnd, WM_COMMAND, IDC_BTN_STOP, 0);
        if (wParam == 4) PostMessage(hWnd, WM_COMMAND, IDC_BTN_CLEAR, 0);
        return 0;

    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
        int idx = -1;
        if (dis->CtlID == IDC_BTN_RECORD) idx = 0;
        else if (dis->CtlID == IDC_BTN_PLAY)   idx = 1;
        else if (dis->CtlID == IDC_BTN_STOP)   idx = 2;
        else if (dis->CtlID == IDC_BTN_CLEAR)  idx = 3;
        if (idx >= 0) { DrawModernButton(dis, idx); return TRUE; }
        return FALSE;
    }

    case WM_TIMER: {
        if (wParam == TIMER_BLINK) {
            g_blinkState = !g_blinkState;
            InvalidateRect(g_hBtnRecord, NULL, FALSE);
        }
        if (wParam == TIMER_HOVER) {
            POINT pt; GetCursorPos(&pt);
            for (int i = 0; i < 4; i++) {
                RECT wr; GetWindowRect(g_btnHwnds[i], &wr);
                bool over = (PtInRect(&wr, pt) != 0);
                int  old = g_btnGlow[i];
                int  tgt = over ? 255 : 0;
                int  step = over ? 28 : 20;
                g_btnGlow[i] += (tgt - old > 0) ? min(step, tgt - old) : max(-step, tgt - old);
                if (g_btnGlow[i] != old)
                    InvalidateRect(g_btnHwnds[i], NULL, FALSE);
            }
        }
        return 0;
    }

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC hdc = (HDC)wParam;
        SetTextColor(hdc, CLR_ACCENT);
        SetBkMode(hdc, TRANSPARENT);
        return (LRESULT)GetStockObject(NULL_BRUSH);
    }

    case WM_CTLCOLOREDIT: {
        HDC hdc = (HDC)wParam;
        SetBkColor(hdc, CLR_CARD);
        SetTextColor(hdc, CLR_GREEN);
        static HBRUSH hBrCard = CreateSolidBrush(CLR_CARD);
        return (LRESULT)hBrCard;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);

        // Background
        HBRUSH hBr = CreateSolidBrush(CLR_BG);
        FillRect(hdc, &rc, hBr);
        DeleteObject(hBr);

        // Subtle dot-grid
        HPEN hGrid = CreatePen(PS_SOLID, 1, RGB(20, 25, 40));
        SelectObject(hdc, hGrid);
        for (int gy2 = 0; gy2 < rc.bottom; gy2 += 36)
            for (int gx2 = 0; gx2 < rc.right; gx2 += 36) {
                SetPixel(hdc, gx2, gy2, RGB(30, 38, 60));
            }
        DeleteObject(hGrid);

        // Top accent bar (3px)
        HBRUSH hBar = CreateSolidBrush(CLR_ACCENT);
        RECT barRc = { 0,0,rc.right,3 };
        FillRect(hdc, &barRc, hBar);
        DeleteObject(hBar);

        // Title shadow + text
        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_hFontTitle);
        SetTextColor(hdc, RGB(0, 70, 90));
        TextOut(hdc, 22, 17, L"ISAACKER", 8);
        SetTextColor(hdc, CLR_ACCENT);
        TextOut(hdc, 20, 15, L"ISAACKER", 8);

        // Version
        HFONT hSmall = CreateFont(13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        SelectObject(hdc, hSmall);
        SetTextColor(hdc, RGB(50, 80, 120));
        TextOut(hdc, 168, 29, L"v4.3", 4);
        DeleteObject(hSmall);

        // Divider below buttons
        HPEN hSep = CreatePen(PS_SOLID, 1, CLR_BORDER);
        SelectObject(hdc, hSep);
        MoveToEx(hdc, 14, 182, NULL); LineTo(hdc, WND_W - 14, 182);
        DeleteObject(hSep);

        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_HSCROLL:
        if ((HWND)lParam == g_hSpeed)
            g_speedFactor = ((int)SendMessage(g_hSpeed, TBM_GETPOS, 0, 0)) / 100.0f;
        return 0;

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDC_BTN_RECORD) {
            if (!g_recording) StartRecording(); else StopRecording();
        }
        else if (id == IDC_BTN_PLAY) {
            if (!g_playing) StartPlayback();
        }
        else if (id == IDC_BTN_STOP) {
            if (g_recording) StopRecording();
            if (g_playing) { g_playing = false; UpdateStatus(L"Playback stopped."); InvalidateRect(g_hBtnPlay, NULL, FALSE); }
        }
        else if (id == IDC_BTN_CLEAR) {
            if (!g_recording && !g_playing) { g_events.clear(); UpdateStatus(L"Memory cleared."); }
            else UpdateStatus(L"Stop recording/playing first.");
        }
        else if (id == IDC_CHK_MOUSE)    g_recordMouse = SendMessage(g_hChkMouse, BM_GETCHECK, 0, 0) == BST_CHECKED;
        else if (id == IDC_CHK_KEYBOARD)   g_recordKeys = SendMessage(g_hChkKeyboard, BM_GETCHECK, 0, 0) == BST_CHECKED;
        else if (id == IDC_DELAY_CHECK)    g_keepDelays = SendMessage(g_hDelayCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
        return 0;
    }

    case WM_DESTROY:
        UnregisterHotKey(hWnd, 1); UnregisterHotKey(hWnd, 2);
        UnregisterHotKey(hWnd, 3); UnregisterHotKey(hWnd, 4);
        KillTimer(hWnd, TIMER_HOVER);
        if (g_recording) StopRecording();
        g_playing = false;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}

int WINAPI WinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int nCmdShow) {
    SetProcessDPIAware();
    InitCommonControls();

    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.style = CS_VREDRAW | CS_HREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"IsaackerClass43";
    RegisterClassEx(&wc);

    int sx = GetSystemMetrics(SM_CXSCREEN), sy = GetSystemMetrics(SM_CYSCREEN);
    g_hWnd = CreateWindowEx(
        WS_EX_TOPMOST, L"IsaackerClass43", L"ISAACKER v4.3",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        (sx - WND_W) / 2, (sy - WND_H) / 2, WND_W, WND_H,
        NULL, NULL, hInstance, NULL
    );
    ShowWindow(g_hWnd, nCmdShow);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return (int)msg.wParam;
}