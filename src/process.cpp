#include "process.h"
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <vector>

namespace {

std::vector<DWORD> FindPids(const std::wstring& exe) {
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return pids;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    DWORD self = GetCurrentProcessId();
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, exe.c_str()) == 0 && pe.th32ProcessID != self) pids.push_back(pe.th32ProcessID);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pids;
}

struct EnumCtx { const std::vector<DWORD>* pids; };

BOOL CALLBACK EnumProc(HWND h, LPARAM l) {
    auto* c = reinterpret_cast<EnumCtx*>(l);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (std::find(c->pids->begin(), c->pids->end(), pid) != c->pids->end()) PostMessageW(h, WM_CLOSE, 0, 0);
    return TRUE;
}

bool Alive(HANDLE h) { return WaitForSingleObject(h, 0) == WAIT_TIMEOUT; }

}  // namespace

bool IsProcessRunning(const std::wstring& exeName) { return !FindPids(exeName).empty(); }

CloseResult CloseProcessesByName(const std::wstring& exeName, int gracefulMs, int forceMs) {
    CloseResult r;
    std::vector<DWORD> pids = FindPids(exeName);
    r.found = (int)pids.size();
    if (pids.empty()) return r;

    std::vector<HANDLE> hs;
    for (DWORD pid : pids) {
        HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
        if (h) hs.push_back(h);
        else r.failed++;
    }

    EnumCtx ctx{&pids};
    EnumWindows(EnumProc, reinterpret_cast<LPARAM>(&ctx));

    ULONGLONG deadline = GetTickCount64() + (ULONGLONG)gracefulMs;
    for (;;) {
        int alive = 0;
        for (HANDLE h : hs) if (Alive(h)) alive++;
        if (alive == 0 || GetTickCount64() >= deadline) break;
        Sleep(100);
    }

    std::vector<HANDLE> left;
    for (HANDLE h : hs) {
        if (Alive(h)) left.push_back(h);
        else r.graceful++;
    }
    for (HANDLE h : left) {
        if (TerminateProcess(h, 1)) r.forced++;
        else r.failed++;
    }
    ULONGLONG fdl = GetTickCount64() + (ULONGLONG)forceMs;
    for (HANDLE h : left) {
        ULONGLONG now = GetTickCount64();
        DWORD wait = now >= fdl ? 0 : (DWORD)(fdl - now);
        if (WaitForSingleObject(h, wait) == WAIT_TIMEOUT) { r.failed++; if (r.forced > 0) r.forced--; }
    }
    for (HANDLE h : hs) CloseHandle(h);
    return r;
}
