#pragma once
// config_xml.h - config model + MSXML6 read/write.
#include <cstdint>
#include <string>
#include <vector>

struct ItemDef {
    const wchar_t* id;
    const wchar_t* label;
    bool defChecked;
    bool global = false;
};
constexpr int kItemCount = 18;
extern const ItemDef kItemDefs[kItemCount];
bool IsGlobalItem(const std::wstring& id);

struct BrowserDef {
    const wchar_t* id;
    const wchar_t* label;
    const wchar_t* exe;
    bool firefox;
    const wchar_t* root;   // env-var path template
    const wchar_t* root2;  // optional second root (e.g. local cache dir), may be nullptr
};
constexpr int kBrowserCount = 5;
extern const BrowserDef kBrowserDefs[kBrowserCount];

struct ItemCfg { std::wstring id; bool checked; };
struct BrowserCfg { std::wstring id; bool enabled; };
struct CustomPath {
    std::wstring name, type, exe, path;  // type: chromium | firefox
    bool enabled = true;
};
struct StatRec { std::wstring time; uint64_t bytes; };

struct Config {
    // General
    int gracefulTimeoutMs = 3000;
    int forceTimeoutMs = 5000;
    int logRetentionDays = 30;
    bool autostart = false;
    bool killBrowsers = true;
    bool dryRun = false;       // GUI "preview only" checkbox
    int chartPoints = 14;      // GUI chart range: 7 or 14
    // Schedule
    bool schedEnabled = false;
    std::wstring schedType = L"daily";  // daily | weekly
    int schedHour = 3, schedMin = 0;
    std::wstring schedDays = L"MON";    // comma list, weekly only
    // Targets
    std::vector<BrowserCfg> browsers;
    std::vector<CustomPath> customs;
    std::vector<std::wstring> cookieWhitelist;
    // System paths
    int minAgeHours = 0;       // 0 = every file in the temp paths is eligible
    std::vector<std::wstring> sysPaths;
    std::vector<std::wstring> excludes;
    // Items + stats
    std::vector<ItemCfg> items;
    std::vector<StatRec> stats;

    bool ItemChecked(const std::wstring& id) const;
    void SetItem(const std::wstring& id, bool v);
    bool BrowserEnabled(const std::wstring& id) const;
    void SetBrowser(const std::wstring& id, bool v);
};

enum class LoadResult { Ok, Missing, Invalid };

Config DefaultConfig();
LoadResult LoadConfig(const std::wstring& path, Config& cfg, std::wstring& err);
bool SaveConfig(const std::wstring& path, const Config& cfg, std::wstring& err);
// Both re-read the file and change only their own part, so the GUI and a CLI run never overwrite each other.
// cfg.stats is updated to the merged list.
bool AppendStat(const std::wstring& path, Config& cfg, const StatRec& rec, std::wstring& err);  // keeps settings on disk
bool SaveSettings(const std::wstring& path, Config& cfg, std::wstring& err);                    // keeps stats on disk
// <exe dir>\<exe base name>.xml  (browser_cleaner.exe -> browser_cleaner.xml)
std::wstring DefaultConfigPath();

// Temp-file age picker: steps through 0 (all), 1, 3, 7, 14, 30, 60, 90, 180, 365 days. dir = +1 / -1.
int StepAgeDays(int days, int dir);
