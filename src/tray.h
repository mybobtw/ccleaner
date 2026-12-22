#pragma once
// tray.h - system tray icon (Shell_NotifyIconW) with right-click menu.
#include <windows.h>
#include <shellapi.h>

constexpr UINT WM_TRAYICON = WM_APP + 1;
enum TrayCmd { IDM_TRAY_SHOW = 1001, IDM_TRAY_RUN = 1002, IDM_TRAY_EXIT = 1003 };

class Tray {
public:
    bool Add(HWND hwnd, HICON icon, const wchar_t* tip);
    void Remove();
    void Balloon(const wchar_t* title, const wchar_t* text);
    void ShowMenu(HWND hwnd);
    bool Active() const { return added_; }

private:
    NOTIFYICONDATAW nid_ = {};
    bool added_ = false;
};
