#include "scheduler.h"
#include "util.h"
#include <cstdio>

namespace {
const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

// Runs schtasks.exe hidden, returns its exit code (or -1 when it cannot start).
int RunSchtasks(const std::wstring& args) {
    wchar_t sysdir[MAX_PATH];
    GetSystemDirectoryW(sysdir, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(sysdir) + L"\\schtasks.exe\" " + args;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::wstring mut = cmd;
    if (!CreateProcessW(nullptr, &mut[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return -1;
    WaitForSingleObject(pi.hProcess, 30000);
    DWORD code = (DWORD)-1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}
}  // namespace

std::wstring ExePath() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    return std::wstring(buf, n);
}

std::wstring BuildSchtasksCreateArgs(const Config& c, const std::wstring& exePath) {
    wchar_t tm[8];
    swprintf(tm, 8, L"%02d:%02d", c.schedHour, c.schedMin);
    std::wstring a = L"/Create /TN " + std::wstring(kTaskName);
    a += L" /TR \"\\\"" + exePath + L"\\\" --run --quiet\"";
    if (c.schedType == L"weekly") a += L" /SC WEEKLY /D " + c.schedDays;
    else a += L" /SC DAILY";
    a += L" /ST " + std::wstring(tm) + L" /F";
    return a;
}

bool SetAutostart(bool on, const std::wstring& exePath, std::wstring& err) {
    HKEY k;
    LONG r = RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr);
    if (r != ERROR_SUCCESS) { err = L"無法開啟 Run 機碼 (" + std::to_wstring(r) + L")"; return false; }
    if (on) {
        std::wstring v = L"\"" + exePath + L"\" --tray";
        r = RegSetValueExW(k, kRunValueName, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
    } else {
        r = RegDeleteValueW(k, kRunValueName);
        if (r == ERROR_FILE_NOT_FOUND) r = ERROR_SUCCESS;
    }
    RegCloseKey(k);
    if (r != ERROR_SUCCESS) { err = L"寫入 Run 機碼失敗 (" + std::to_wstring(r) + L")"; return false; }
    return true;
}

bool GetAutostart() {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return false;
    bool has = RegQueryValueExW(k, kRunValueName, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(k);
    return has;
}

bool ApplySchedule(const Config& cfg, std::wstring& err) {
    if (cfg.schedEnabled) {
        int rc = RunSchtasks(BuildSchtasksCreateArgs(cfg, ExePath()));
        if (rc != 0) { err = L"schtasks /Create 失敗 (結束代碼 " + std::to_wstring(rc) + L")"; return false; }
        return true;
    }
    // Delete only if it exists (exit code 1 = not found => already clean).
    int q = RunSchtasks(L"/Query /TN " + std::wstring(kTaskName));
    if (q != 0) return true;
    int rc = RunSchtasks(L"/Delete /TN " + std::wstring(kTaskName) + L" /F");
    if (rc != 0) { err = L"schtasks /Delete 失敗 (結束代碼 " + std::to_wstring(rc) + L")"; return false; }
    return true;
}
