/*
 * Wayland driver window/popup behavior tests.
 *
 * These tests exercise the Win32-visible surface-role integration that the
 * winewayland driver adds: owned popups and nested popups cascade visibility
 * with their owners, swallow WM_SHOWWINDOW like native WinUI PopupHost
 * windows, and layered popups remain translucent. Protocol-level assertions
 * (xdg_popup, opaque regions, background blur, frame callbacks, activation,
 * xdg-shell v5 bounds/capabilities) are checked by the wayland integration
 * harness against the WAYLAND_DEBUG log from this executable.
 */

#define WIN32_LEAN_AND_MEAN
#include <stdarg.h>
#include <windows.h>

#include "wine/test.h"

static HWND owner, popup, nested, layered;
static HINSTANCE instance;
static BOOL parent_opening_ready;
static UINT parent_opening_count;
static UINT parent_closing_count;

static void pump_messages(unsigned int ms)
{
    MSG msg;
    DWORD end = GetTickCount() + ms;

    while (GetTickCount() < end)
    {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(5);
    }
}

static LRESULT CALLBACK popup_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    /* Native WinUI PopupHost windows consume WM_SHOWWINDOW themselves and do
     * not delegate to DefWindowProc. */
    if (msg == WM_SHOWWINDOW)
    {
        HWND parent = GetWindow(hwnd, GW_OWNER);

        if (wparam == SW_SHOWNORMAL && lparam == SW_PARENTOPENING)
        {
            parent_opening_count++;
            if (parent &&
                (!IsWindowVisible(parent) || (GetWindowLongW(parent, GWL_STYLE) & WS_MINIMIZE)))
                parent_opening_ready = FALSE;
        }
        if (wparam == SW_HIDE && lparam == SW_PARENTCLOSING)
            parent_closing_count++;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

static void reset_message_state(void)
{
    parent_opening_ready = TRUE;
    parent_opening_count = 0;
    parent_closing_count = 0;
}

static void test_owned_popup_wayland(void)
{
    WNDCLASSW owner_cls = {0}, popup_cls = {0};
    RECT r;
    INT screen_w, screen_h;
    COLORREF key;
    BYTE alpha;
    DWORD flags;

    instance = GetModuleHandleW(NULL);
    owner_cls.lpfnWndProc = DefWindowProcW;
    owner_cls.hInstance = instance;
    owner_cls.lpszClassName = L"WineWaylandTestOwner";
    popup_cls.lpfnWndProc = popup_proc;
    popup_cls.hInstance = instance;
    popup_cls.lpszClassName = L"WineWaylandTestPopup";
    ok(RegisterClassW(&owner_cls), "RegisterClassW owner failed: %lu\n", GetLastError());
    ok(RegisterClassW(&popup_cls), "RegisterClassW popup failed: %lu\n", GetLastError());

    owner = CreateWindowExW(WS_EX_APPWINDOW, owner_cls.lpszClassName, L"owner",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 320, 220, NULL, NULL,
            instance, NULL);
    ok(owner != NULL, "Failed to create owner window.\n");
    pump_messages(80);

    popup = CreateWindowExW(WS_EX_TOOLWINDOW, popup_cls.lpszClassName, L"popup",
            WS_POPUP | WS_VISIBLE, 80, 80, 160, 90, owner, NULL, instance, NULL);
    ok(popup != NULL, "Failed to create owned popup.\n");
    pump_messages(80);
    ok(GetWindow(popup, GW_OWNER) == owner, "Popup owner mismatch.\n");
    ok(IsWindowVisible(popup), "Owned popup should be visible initially.\n");

    nested = CreateWindowExW(WS_EX_TOOLWINDOW, popup_cls.lpszClassName, L"nested",
            WS_POPUP | WS_VISIBLE, 100, 100, 90, 50, popup, NULL, instance, NULL);
    ok(nested != NULL, "Failed to create nested owned popup.\n");
    pump_messages(80);
    ok(GetWindow(nested, GW_OWNER) == popup, "Nested popup owner mismatch.\n");
    ok(IsWindowVisible(nested), "Nested popup should be visible initially.\n");

    layered = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED, popup_cls.lpszClassName,
            L"layered popup", WS_POPUP | WS_VISIBLE, 120, 50, 100, 50, owner, NULL,
            instance, NULL);
    ok(layered != NULL, "Failed to create layered owned popup.\n");
    if (layered)
    {
        ok(SetLayeredWindowAttributes(layered, 0, 200, LWA_ALPHA),
                "SetLayeredWindowAttributes failed.\n");
        pump_messages(80);
        ok(GetLayeredWindowAttributes(layered, &key, &alpha, &flags) &&
                (flags & LWA_ALPHA) && alpha == 200,
                "Layered popup alpha attributes mismatch: flags=%#lx alpha=%u.\n",
                (unsigned long)flags, alpha);
        ok(IsWindowVisible(layered), "Layered owned popup should be visible.\n");
    }

    reset_message_state();
    ShowWindow(owner, SW_MINIMIZE);
    ok(!IsWindowVisible(popup), "Owned popup must hide when owner minimizes.\n");
    ok(!IsWindowVisible(nested), "Nested popup must hide when owner minimizes.\n");
    if (layered) ok(!IsWindowVisible(layered), "Layered popup must hide when owner minimizes.\n");
    ok(parent_closing_count >= 2,
            "Owned popups must receive WM_SHOWWINDOW(SW_PARENTCLOSING), got %u.\n",
            parent_closing_count);

    reset_message_state();
    ShowWindow(owner, SW_RESTORE);
    pump_messages(80);
    ok(IsWindowVisible(popup), "Owned popup must restore with owner.\n");
    ok(IsWindowVisible(nested), "Nested popup must restore with owner.\n");
    if (layered) ok(IsWindowVisible(layered), "Layered popup must restore with owner.\n");
    ok(parent_opening_count >= 2,
            "Owned popups must receive WM_SHOWWINDOW(SW_PARENTOPENING), got %u.\n",
            parent_opening_count);
    ok(parent_opening_ready, "Popup owners must be visible and restored before popup show.\n");

    /* Move the popup toward the bottom-right output edge to exercise
     * compositor slide constraints and xdg_popup reposition/reconfigure. */
    screen_w = GetSystemMetrics(SM_CXSCREEN);
    screen_h = GetSystemMetrics(SM_CYSCREEN);
    ok(popup != NULL, "Popup missing for edge placement test.\n");
    if (popup)
    {
        SetWindowPos(popup, HWND_TOP, screen_w - 90, screen_h - 70, 0, 0,
                SWP_NOSIZE | SWP_NOACTIVATE);
        pump_messages(120);
        GetWindowRect(popup, &r);
        ok(r.right > r.left && r.bottom > r.top, "Popup rect invalid after edge move.\n");
    }

    reset_message_state();
    ShowWindow(owner, SW_HIDE);
    ok(!IsWindowVisible(popup), "Owned popup must hide when owner hides.\n");
    ok(!IsWindowVisible(nested), "Nested popup must hide when owner hides.\n");
    if (layered) ok(!IsWindowVisible(layered), "Layered popup must hide when owner hides.\n");
    ok(parent_closing_count >= 2,
            "Owned popups must receive SW_PARENTCLOSING on owner hide, got %u.\n",
            parent_closing_count);

    reset_message_state();
    ShowWindow(owner, SW_SHOW);
    pump_messages(80);
    ok(IsWindowVisible(popup), "Owned popup must show with owner.\n");
    ok(IsWindowVisible(nested), "Nested popup must show with owner.\n");
    ok(parent_opening_ready, "Popup owners must be ready before popup show.\n");

    reset_message_state();
    ShowWindow(owner, SW_HIDE);
    ShowWindow(owner, SW_SHOWNA);
    pump_messages(80);
    ok(IsWindowVisible(owner), "Owner must be visible after SW_SHOWNA from hidden.\n");
    ok(IsWindowVisible(popup), "Owned popup must show after SW_SHOWNA from hidden owner.\n");

    if (layered) DestroyWindow(layered);
    if (nested) DestroyWindow(nested);
    if (popup) DestroyWindow(popup);
    if (owner) DestroyWindow(owner);
    UnregisterClassW(popup_cls.lpszClassName, popup_cls.hInstance);
    UnregisterClassW(owner_cls.lpszClassName, owner_cls.hInstance);
}

START_TEST(wayland)
{
    test_owned_popup_wayland();
}
