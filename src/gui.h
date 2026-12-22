#pragma once
// gui.h - owner-drawn layered window (GDI+) front end.
#include <windows.h>
#include <string>

extern const wchar_t* kGuiClass;

UINT ShowMeMessage();          // registered window message used to wake the running instance
bool WakeExistingWindow();     // true when another instance's window was found and signalled
int RunGui(HINSTANCE hInst, const std::wstring& configPath, bool startHidden);
