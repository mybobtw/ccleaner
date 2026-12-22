#pragma once
// process.h - find and close browser processes (WM_CLOSE first, TerminateProcess after timeout).
#include <string>

struct CloseResult {
    int found = 0;
    int graceful = 0;
    int forced = 0;
    int failed = 0;
};

bool IsProcessRunning(const std::wstring& exeName);
CloseResult CloseProcessesByName(const std::wstring& exeName, int gracefulMs, int forceMs);
