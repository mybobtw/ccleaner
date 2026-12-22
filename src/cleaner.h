#pragma once
// cleaner.h - cleaning engine: target resolution, deletes, SQLite/JSON edits, summaries.
#include "config_xml.h"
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
    std::vector<std::wstring> only;  // target ids (edge, chrome, ..., temp, custom ids); empty = all enabled
};

struct Summary {
    uint64_t bytes = 0;
    uint32_t files = 0;
    uint32_t skipped = 0;  // locked / access denied
    uint32_t failed = 0;
    uint32_t dbOps = 0;    // databases / config files modified
    uint32_t ms = 0;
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
std::string BuildCookieSql(const std::vector<std::wstring>& whitelist, bool firefox);

std::vector<BrowserTarget> ResolveTargets(const Config& cfg);
std::vector<std::wstring> EnumProfiles(const BrowserTarget& t);

// Deletes every value of an HKCU registry key (default: the Win+R "Run" dialog history, RunMRU).
// Returns how many values were (or, with dryRun, would be) removed; failed counts values that could not be deleted.
int ClearRunMru(bool dryRun, int* failed = nullptr, const wchar_t* subKey = nullptr);

Summary RunClean(const Config& cfg, const Options& opt, const LogFn& log,
                 const std::atomic<bool>* cancel = nullptr, const ProgressFn& progress = nullptr);
std::wstring SummaryLine(const Summary& s, bool dryRun);
std::wstring NowIso();   // YYYY-MM-DDTHH:MM:SS (local)
void WriteRunLog(const std::wstring& configPath, const std::wstring& line, int retentionDays);
