#pragma once
// cleaner.h - cleaning engine: target resolution, deletes, SQLite/JSON edits, summaries.
#include "config_xml.h"
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct Options {
    bool dryRun = false;
    bool noKill = false;
    bool includeTemp = false;
    bool skipTemp = false;
    std::vector<std::wstring> only;  // target ids (edge, chrome, ..., temp, runmru, clipboard, recyclebin, custom ids); empty = all enabled
};

struct Summary {
    uint64_t bytes = 0;
    uint32_t files = 0;
    uint32_t skipped = 0;  // locked / access denied
    uint32_t failed = 0;
    uint32_t dbOps = 0;    // databases / config files modified
    uint32_t ms = 0;
    std::wstring note;  // extra warning appended to the summary line
};

struct BrowserTarget {
    std::wstring id, label, exe;
    bool firefox = false;
    bool enabled = true;
    bool custom = false;
    std::vector<std::wstring> roots;  // expanded
};

using LogFn = std::function<void(const std::wstring&)>;
using ProgressFn = std::function<void(int percent)>;  // 0..100, never decreases

std::wstring FormatBytes(uint64_t b);                       // 1024 based, B/KB/MB/GB/TB
bool WildcardMatch(const std::wstring& pat, const std::wstring& s);  // case-insensitive * ?
std::wstring ExpandEnv(const std::wstring& s);
bool IsDangerousRoot(const std::wstring& path);

// text editors (exposed for tests)
std::string JsonRemoveStringKey(const std::string& t, const std::string& objKey, const std::string& key);
std::string JsonEmptyObject(const std::string& t, const std::string& key);
std::string RemovePrefLines(const std::string& t, const std::string& needle);
// Held while a cleaning runs (GUI or CLI) so two never overlap. nullptr = another one is running. Release: CloseHandle.
HANDLE TryCleanLock(const wchar_t* name = L"Local\\BrowserCleaner_Clean_Mutex");
// Whitelist entry ("*.a.com", "https://a.com/x", IDN) -> bare ASCII domain; "" when it cannot be understood.
std::string NormalizeDomain(const std::wstring& entry);
// "" when any whitelist entry is not understood: then nothing may be deleted.
std::string BuildCookieSql(const std::vector<std::wstring>& whitelist, bool firefox);

std::vector<BrowserTarget> ResolveTargets(const Config& cfg);
std::vector<std::wstring> EnumProfiles(const BrowserTarget& t);

// Deletes every value of an HKCU registry key (default: the Win+R "Run" dialog history, RunMRU).
// Returns how many values were (or, with dryRun, would be) removed; failed counts values that could not be deleted.
int ClearRunMru(bool dryRun, int* failed = nullptr, const wchar_t* subKey = nullptr);

// Windows calls behind the clipboard and Recycle Bin targets; tests pass fakes.
struct SystemOps {
    std::function<bool()> clipboardHasData;
    std::function<DWORD()> emptyClipboard;  // 0 = ok, else a Win32 error
    std::function<HRESULT(uint64_t& items, uint64_t& bytes)> queryBin;
    std::function<HRESULT()> emptyBin;
};

Summary RunClean(const Config& cfg, const Options& opt, const LogFn& log,
                 const std::atomic<bool>* cancel = nullptr, const ProgressFn& progress = nullptr,
                 const SystemOps* sys = nullptr);  // nullptr = the real system
std::wstring SummaryLine(const Summary& s, bool dryRun);
std::wstring NowIso();   // YYYY-MM-DDTHH:MM:SS (local)
void WriteRunLog(const std::wstring& configPath, const std::wstring& line, int retentionDays);
