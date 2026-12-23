// test_core.cpp - unit + fixture tests. Never touches real browser data or the real %TEMP%.
#include "../src/cleaner.h"
#include "../src/config_xml.h"
#include "../src/process.h"
#include "../src/scheduler.h"
#include "../src/sqlite_helper.h"
#include "../src/util.h"
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) { g_pass++; } else { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ_W(a, b) do { std::wstring _a = (a), _b = (b); if (_a == _b) g_pass++; else { g_fail++; \
    wprintf(L"FAIL %hs:%d  [%ls] != [%ls]\n", __FILE__, __LINE__, _a.c_str(), _b.c_str()); } } while (0)
#define CHECK_EQ_S(a, b) do { std::string _a = (a), _b = (b); if (_a == _b) g_pass++; else { g_fail++; \
    printf("FAIL %s:%d  [%s] != [%s]\n", __FILE__, __LINE__, _a.c_str(), _b.c_str()); } } while (0)

static std::wstring g_root;  // per-run scratch dir

static void Mk(const std::wstring& dir) { CreateDirectoryW(dir.c_str(), nullptr); }
static void Put(const std::wstring& path, const std::string& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { printf("cannot create fixture\n"); exit(2); }
    DWORD n;
    if (!data.empty()) WriteFile(h, data.data(), (DWORD)data.size(), &n, nullptr);
    CloseHandle(h);
}
static std::string Get(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "<missing>";
    LARGE_INTEGER sz;
    GetFileSizeEx(h, &sz);
    std::string s((size_t)sz.QuadPart, '\0');
    DWORD n = 0;
    if (sz.QuadPart) ReadFile(h, &s[0], (DWORD)sz.QuadPart, &n, nullptr);
    CloseHandle(h);
    return s;
}
static void RmTree(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::wstring n = fd.cFileName;
            if (n == L"." || n == L"..") continue;
            std::wstring p = dir + L"\\" + n;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) RmTree(p);
            else { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(p.c_str()); }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}
static long long Count(const std::wstring& db, const char* sql) {
    long long v = -1;
    SqlScalar(db, sql, v);
    return v;
}

static void TestFormat() {
    CHECK_EQ_W(FormatBytes(0), L"0 B");
    CHECK_EQ_W(FormatBytes(1023), L"1023 B");
    CHECK_EQ_W(FormatBytes(1024), L"1.00 KB");
    CHECK_EQ_W(FormatBytes(1536), L"1.50 KB");
    CHECK_EQ_W(FormatBytes(1024ull * 1024), L"1.00 MB");
    CHECK_EQ_W(FormatBytes(5ull * 1024 * 1024 * 1024), L"5.00 GB");
}

static void TestWildcard() {
    CHECK(WildcardMatch(L"*.lock", L"a.LOCK"));
    CHECK(!WildcardMatch(L"*.lock", L"a.lock.txt"));
    CHECK(WildcardMatch(L"a?c", L"abc"));
    CHECK(!WildcardMatch(L"a?c", L"ac"));
    CHECK(WildcardMatch(L"*", L""));
    CHECK(WildcardMatch(L"C:\\x\\*\\keep*", L"c:\\X\\y\\KEEP.txt"));
    CHECK(!WildcardMatch(L"abc", L"abcd"));
}

static void TestDanger() {
    CHECK(IsDangerousRoot(L"C:\\"));
    CHECK(IsDangerousRoot(L""));
    CHECK(IsDangerousRoot(ExpandEnv(L"%USERPROFILE%")));
    CHECK(IsDangerousRoot(ExpandEnv(L"%SystemRoot%") + L"\\"));
    CHECK(!IsDangerousRoot(ExpandEnv(L"%USERPROFILE%") + L"\\AppData\\Local\\Temp"));

    const std::wstring win = ExpandEnv(L"%SystemRoot%"), prof = ExpandEnv(L"%USERPROFILE%"), pf = ExpandEnv(L"%ProgramFiles%");
    std::wstring fwd = win;
    for (auto& ch : fwd) if (ch == L'\\') ch = L'/';
    wchar_t shortPf[MAX_PATH] = {}, docs[MAX_PATH] = {};
    CHECK(GetShortPathNameW(pf.c_str(), shortPf, MAX_PATH) > 0);
    CHECK(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, docs) == S_OK);
    for (const std::wstring& p : {std::wstring(L"C:"), fwd, win + L"\\System32", win + L"\\System32\\..",
                                  win + L"\\Temp\\..\\System32", win + L".", L"\\\\?\\" + win, pf + L"\\Common Files",
                                  std::wstring(shortPf), prof + L"\\..", prof + L"\\AppData", prof + L"\\Documents",
                                  prof + L"\\Desktop", prof + L"\\Downloads", std::wstring(docs)}) {
        if (!IsDangerousRoot(p)) wprintf(L"not refused: %ls\n", p.c_str());
        CHECK(IsDangerousRoot(p));
    }
    std::wstring rootFwd = g_root;
    for (auto& ch : rootFwd) if (ch == L'\\') ch = L'/';
    for (const std::wstring& p : {ExpandEnv(L"%TEMP%"), ExpandEnv(L"%LOCALAPPDATA%\\Temp"), win + L"\\Temp",
                                  win + L"_bc_none", g_root, rootFwd}) {
        if (IsDangerousRoot(p)) wprintf(L"not allowed: %ls\n", p.c_str());
        CHECK(!IsDangerousRoot(p));
    }
}

static void TestJson() {
    CHECK_EQ_S(JsonRemoveStringKey("{\"a\":1,\"savefile\":{\"default_directory\":\"C:\\\\x\",\"o\":2},\"b\":3}", "savefile", "default_directory"),
               "{\"a\":1,\"savefile\":{\"o\":2},\"b\":3}");
    CHECK_EQ_S(JsonRemoveStringKey("{\"savefile\":{\"default_directory\":\"x\"}}", "savefile", "default_directory"),
               "{\"savefile\":{}}");
    CHECK_EQ_S(JsonRemoveStringKey("{\"savefile\":{\"o\":2,\"default_directory\":\"a\\\"b\"}}", "savefile", "default_directory"),
               "{\"savefile\":{\"o\":2}}");
    CHECK_EQ_S(JsonRemoveStringKey("{\"download\":{\"default_directory\":\"x\"}}", "savefile", "default_directory"),
               "{\"download\":{\"default_directory\":\"x\"}}");
    CHECK_EQ_S(JsonEmptyObject("{\"geolocation\":{\"https://a.com,*\":{\"setting\":1}},\"x\":{\"geolocation\":2}}", "geolocation"),
               "{\"geolocation\":{},\"x\":{\"geolocation\":2}}");
    CHECK_EQ_S(JsonEmptyObject("{\"q\":1}", "geolocation"), "{\"q\":1}");
    CHECK_EQ_S(RemovePrefLines("user_pref(\"a\", 1);\nuser_pref(\"browser.download.lastDir\", \"C:\\\\x\");\nuser_pref(\"b\", 2);\n",
                               "browser.download.lastDir"),
               "user_pref(\"a\", 1);\nuser_pref(\"b\", 2);\n");
}

static void TestCookieSql() {
    CHECK_EQ_S(BuildCookieSql({}, false), "DELETE FROM cookies");
    std::string s = BuildCookieSql({L"Example.com", L".keep.org"}, false);
    CHECK(s.find("host_key='example.com'") != std::string::npos);
    CHECK(s.find("host_key LIKE '%.keep.org'") != std::string::npos);
    CHECK_EQ_S(BuildCookieSql({L"Example.com", L".keep.org", L"bad';drop table x;--"}, false), "");
    CHECK_EQ_S(NormalizeDomain(L"*.google.com"), "google.com");
    CHECK_EQ_S(NormalizeDomain(L"https://google.com"), "google.com");
    CHECK_EQ_S(NormalizeDomain(L"https://Google.com:443/a?b"), "google.com");
    CHECK_EQ_S(NormalizeDomain(L"google.com."), "google.com");
    CHECK_EQ_S(NormalizeDomain(L"b\u00FCcher.example"), "xn--bcher-kva.example");
    for (const wchar_t* bad : {L"*", L"goo*le.com", L"a.com, b.com", L"https://", L"a..com", L"fa\u00DF.de", L""})
        CHECK_EQ_S(NormalizeDomain(bad), "");
    CHECK(BuildCookieSql({L"www.google.com"}, false).find("host_key='.google.com'") != std::string::npos);
    CHECK(BuildCookieSql({L"google"}, false).find("LIKE 'google.%'") != std::string::npos);
    CHECK(BuildCookieSql({L"a.com"}, true).find("FROM moz_cookies WHERE NOT (host='a.com'") != std::string::npos);
}

static void TestConfig() {
    Config d = DefaultConfig();
    CHECK((int)d.items.size() == kItemCount);
    CHECK(d.ItemChecked(L"history") && d.ItemChecked(L"temp") && d.ItemChecked(L"compact"));
    CHECK(!d.ItemChecked(L"passwords") && !d.ItemChecked(L"forms") && !d.ItemChecked(L"bookmarkbak") && !d.ItemChecked(L"cookies"));
    CHECK((int)d.items.size() == 18);
    CHECK(d.ItemChecked(L"clipboard") && d.ItemChecked(L"recyclebin"));
    CHECK(IsGlobalItem(L"temp") && IsGlobalItem(L"runmru") && IsGlobalItem(L"clipboard") && IsGlobalItem(L"recyclebin"));
    CHECK(!IsGlobalItem(L"cookies") && !IsGlobalItem(L"nope"));
    CHECK(d.gracefulTimeoutMs == 3000 && d.forceTimeoutMs == 5000 && d.minAgeHours == 0);
    CHECK(StepAgeDays(0, 1) == 1 && StepAgeDays(1, 1) == 3 && StepAgeDays(30, 1) == 60 && StepAgeDays(365, 1) == 365);
    CHECK(StepAgeDays(365, -1) == 180 && StepAgeDays(3, -1) == 1 && StepAgeDays(1, -1) == 0 && StepAgeDays(0, -1) == 0);
    CHECK(StepAgeDays(5, 1) == 7 && StepAgeDays(5, -1) == 3);

    std::wstring f = g_root + L"\\cfg.xml", err;
    Config c = DefaultConfig();
    c.SetItem(L"cookies", true);
    c.SetItem(L"recyclebin", false);
    c.SetBrowser(L"opera", false);
    c.schedEnabled = true; c.schedType = L"weekly"; c.schedHour = 7; c.schedMin = 5; c.schedDays = L"MON,FRI";
    c.cookieWhitelist = {L"a.com", L"b.org"};
    c.minAgeHours = 6; c.excludes = {L"*.keep", L"x<&>y"}; c.sysPaths = {L"%TEMP%", L"C:\\Temp\\z"};
    c.logRetentionDays = 9; c.autostart = true; c.killBrowsers = false; c.dryRun = true; c.chartPoints = 7;
    CustomPath cp; cp.name = L"Vivaldi & Co"; cp.type = L"chromium"; cp.exe = L"vivaldi.exe"; cp.path = L"C:\\v\\User Data"; cp.enabled = false;
    c.customs.push_back(cp);
    c.stats = {{L"2026-12-01T10:00:00", 123}, {L"2026-12-02T10:00:00", 4567890123ull}};
    CHECK(SaveConfig(f, c, err));
    Config l;
    CHECK(LoadConfig(f, l, err) == LoadResult::Ok);
    CHECK(l.ItemChecked(L"cookies") && !l.BrowserEnabled(L"opera") && l.BrowserEnabled(L"edge"));
    CHECK(!l.ItemChecked(L"recyclebin") && l.ItemChecked(L"clipboard"));
    CHECK(l.schedEnabled && l.schedType == L"weekly" && l.schedHour == 7 && l.schedMin == 5 && l.schedDays == L"MON,FRI");
    CHECK(l.cookieWhitelist == c.cookieWhitelist && l.minAgeHours == 6 && l.excludes == c.excludes && l.sysPaths == c.sysPaths);
    CHECK(l.logRetentionDays == 9 && l.autostart && !l.killBrowsers && l.dryRun && l.chartPoints == 7);
    CHECK(l.customs.size() == 1 && l.customs[0].name == cp.name && l.customs[0].path == cp.path && !l.customs[0].enabled);
    CHECK(l.stats.size() == 2 && l.stats[1].bytes == 4567890123ull);

    Config m;
    CHECK(LoadConfig(g_root + L"\\nope.xml", m, err) == LoadResult::Missing);
    Put(g_root + L"\\bad.xml", "<BrowserCleaner><General>");
    CHECK(LoadConfig(g_root + L"\\bad.xml", m, err) == LoadResult::Invalid);
    Put(g_root + L"\\root.xml", "<Other/>");
    CHECK(LoadConfig(g_root + L"\\root.xml", m, err) == LoadResult::Invalid);
    Put(g_root + L"\\val.xml", "<BrowserCleaner><Items><Item id=\"cache\" checked=\"maybe\"/></Items></BrowserCleaner>");
    CHECK(LoadConfig(g_root + L"\\val.xml", m, err) == LoadResult::Invalid);
    Put(g_root + L"\\num.xml", "<BrowserCleaner><General><GracefulTimeoutMs>abc</GracefulTimeoutMs></General></BrowserCleaner>");
    CHECK(LoadConfig(g_root + L"\\num.xml", m, err) == LoadResult::Invalid);
    Put(g_root + L"\\clamp.xml", "<BrowserCleaner><General><LogRetentionDays>99999</LogRetentionDays></General></BrowserCleaner>");
    CHECK(LoadConfig(g_root + L"\\clamp.xml", m, err) == LoadResult::Ok && m.logRetentionDays == 3650);
    Put(g_root + L"\\old.xml", "<BrowserCleaner><Items><Item id=\"cache\" checked=\"false\"/></Items></BrowserCleaner>");
    Config o;
    CHECK(LoadConfig(g_root + L"\\old.xml", o, err) == LoadResult::Ok);
    CHECK(!o.ItemChecked(L"cache") && o.ItemChecked(L"clipboard") && o.ItemChecked(L"recyclebin"));
    Put(g_root + L"\\off.xml", "<BrowserCleaner><Items><Item id=\"clipboard\" checked=\"false\"/><Item id=\"recyclebin\" checked=\"false\"/></Items></BrowserCleaner>");
    CHECK(LoadConfig(g_root + L"\\off.xml", o, err) == LoadResult::Ok);
    CHECK(!o.ItemChecked(L"clipboard") && !o.ItemChecked(L"recyclebin"));
    Put(g_root + L"\\dtd.xml", "<!DOCTYPE x [<!ENTITY e \"v\">]><BrowserCleaner/>");
    CHECK(LoadConfig(g_root + L"\\dtd.xml", m, err) == LoadResult::Invalid);
}

static void TestCleanLock() {
    // private name: never collides with a real run
    std::wstring name = L"Local\\BrowserCleanerTest_Clean_" + std::to_wstring(GetCurrentProcessId());
    HANDLE a = TryCleanLock(name.c_str());
    CHECK(a != nullptr);
    CHECK(TryCleanLock(name.c_str()) == nullptr);
    if (a) CloseHandle(a);
    HANDLE b = TryCleanLock(name.c_str());
    CHECK(b != nullptr);
    if (b) CloseHandle(b);
}

static void TestConfigMerge() {
    std::wstring f = g_root + L"\\merge.xml", err;
    CHECK(SaveConfig(f, DefaultConfig(), err));
    Config gui, cli, disk;
    CHECK(LoadConfig(f, gui, err) == LoadResult::Ok);
    CHECK(LoadConfig(f, cli, err) == LoadResult::Ok);
    CHECK(AppendStat(f, cli, {L"t", 111}, err));
    gui.minAgeHours = 72;
    CHECK(SaveSettings(f, gui, err));
    CHECK(gui.stats.size() == 1 && gui.stats[0].bytes == 111);
    CHECK(AppendStat(f, cli, {L"t", 222}, err));  // cli is stale
    CHECK(LoadConfig(f, disk, err) == LoadResult::Ok && disk.minAgeHours == 72 && disk.stats.size() == 2);
    CHECK(AppendStat(f, gui, {L"t", 333}, err));
    CHECK(gui.stats.size() == 3);
    for (int i = 0; i < 40; i++) CHECK(AppendStat(f, cli, {L"t", 1000ull + i}, err));
    CHECK(LoadConfig(f, disk, err) == LoadResult::Ok && disk.stats.size() == 30 && disk.stats.back().bytes == 1039);

    std::wstring n = g_root + L"\\merge_new.xml";
    Config fresh = DefaultConfig();
    fresh.minAgeHours = 24;
    CHECK(AppendStat(n, fresh, {L"t", 1}, err));
    CHECK(LoadConfig(n, disk, err) == LoadResult::Ok && disk.minAgeHours == 24 && disk.stats.size() == 1);
}

static void TestSql() {
    CHECK(SqlLibAvailable());
    std::wstring db = g_root + L"\\t.sqlite";
    Put(db, "");
    CHECK(SqlRun(db, {"CREATE TABLE t(a)", "INSERT INTO t VALUES(1)", "INSERT INTO t VALUES(2)"}, false).st == SqlStatus::Ok);
    CHECK(Count(db, "SELECT COUNT(*) FROM t") == 2);
    CHECK(SqlRun(db, {"DELETE FROM t WHERE a=1", "DELETE FROM missing_table"}, false).st == SqlStatus::Ok);
    CHECK(Count(db, "SELECT COUNT(*) FROM t") == 1);
    CHECK(!IsFileW(db + L".tmp"));
    SqlOutcome bad = SqlRun(db, {"DELETE FROM t", "SELEKT broken"}, false);
    CHECK(bad.st == SqlStatus::Failed);
    CHECK(Count(db, "SELECT COUNT(*) FROM t") == 1);  // rolled back / restored
    CHECK(!IsFileW(db + L".tmp"));
    CHECK(SqlRun(db, {}, true).st == SqlStatus::Ok);  // VACUUM
    CHECK(SqlRun(g_root + L"\\none.sqlite", {"DELETE FROM t"}, false).st == SqlStatus::Missing);
    // locked: hold the file with no sharing
    HANDLE h = CreateFileW(db.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(SqlRun(db, {"DELETE FROM t"}, false).st == SqlStatus::Locked);
    CloseHandle(h);
    CHECK(!IsFileW(db + L".tmp"));
    CHECK(Count(db, "SELECT COUNT(*) FROM t") == 1);
}

static void TestProcess() {
    CHECK(!IsProcessRunning(L"bc_no_such_process_zzz.exe"));
    CloseResult r = CloseProcessesByName(L"bc_no_such_process_zzz.exe", 10, 10);
    CHECK(r.found == 0 && r.failed == 0);
}

static void TestSchtasks() {
    Config c = DefaultConfig();
    c.schedHour = 3; c.schedMin = 30;
    CHECK_EQ_W(BuildSchtasksCreateArgs(c, L"C:\\x y\\bc.exe"),
               L"/Create /TN BrowserCleaner /TR \"\\\"C:\\x y\\bc.exe\\\" --run --quiet\" /SC DAILY /ST 03:30 /F");
    c.schedType = L"weekly"; c.schedDays = L"MON,THU";
    CHECK(BuildSchtasksCreateArgs(c, L"C:\\bc.exe").find(L"/SC WEEKLY /D MON,THU /ST 03:30") != std::wstring::npos);
}

// Fake clipboard and Recycle Bin: the tests never call the real ones.
struct FakeSys {
    bool clip = true;
    DWORD clipErr = 0;
    uint64_t items = 3, bytes = 4096, leftItems = 0, leftBytes = 0;
    HRESULT queryHr = S_OK, emptyHr = S_OK;
    int clipEmptied = 0, binEmptied = 0;
};
static FakeSys g_sys;

static Summary RunFx(const Config& cfg, const Options& opt, const LogFn& log, const std::atomic<bool>* cancel = nullptr,
                     const ProgressFn& progress = nullptr) {
    SystemOps ops;
    ops.clipboardHasData = []() { return g_sys.clip; };
    ops.emptyClipboard = []() -> DWORD {
        g_sys.clipEmptied++;
        if (g_sys.clipErr == 0) g_sys.clip = false;
        return g_sys.clipErr;
    };
    ops.queryBin = [](uint64_t& items, uint64_t& bytes) -> HRESULT {
        if (SUCCEEDED(g_sys.queryHr)) { items = g_sys.items; bytes = g_sys.bytes; }
        return g_sys.queryHr;
    };
    ops.emptyBin = []() -> HRESULT {
        g_sys.binEmptied++;
        if (g_sys.items == 0) return E_UNEXPECTED;
        g_sys.items = g_sys.leftItems;
        g_sys.bytes = g_sys.leftBytes;
        return g_sys.emptyHr;
    };
    return RunClean(cfg, opt, log, cancel, progress, &ops);
}

static Config FixtureCfg(const std::wstring& ud, const std::wstring& tmpDir) {
    Config c = DefaultConfig();
    for (auto& b : c.browsers) b.enabled = false;  // never touch real browsers
    CustomPath cp; cp.name = L"Fixture"; cp.type = L"chromium"; cp.exe = L"bc_fixture_none.exe"; cp.path = ud; cp.enabled = true;
    c.customs.push_back(cp);
    c.sysPaths = {tmpDir};  // never the real %TEMP%
    c.minAgeHours = 24;
    c.killBrowsers = false;
    c.SetItem(L"runmru", false);  // never touch the real Run dialog history
    c.SetItem(L"clipboard", false);
    c.SetItem(L"recyclebin", false);
    return c;
}

static void TestRunMru() {
    // private key only; the real RunMRU is never touched
    std::wstring sub = L"Software\\BrowserCleanerTest_" + std::to_wstring(GetCurrentProcessId());
    HKEY k = nullptr;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &k, nullptr) == ERROR_SUCCESS);
    const wchar_t* v = L"cmd\\1";
    for (const wchar_t* n : {L"a", L"b", L"c", L"MRUList"})
        RegSetValueExW(k, n, 0, REG_SZ, (const BYTE*)v, (DWORD)((wcslen(v) + 1) * sizeof(wchar_t)));
    int failed = -1;
    CHECK(ClearRunMru(true, &failed, sub.c_str()) == 4 && failed == 0);   // dry run counts, deletes nothing
    DWORD cnt = 0;
    RegQueryInfoKeyW(k, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &cnt, nullptr, nullptr, nullptr, nullptr);
    CHECK(cnt == 4);
    CHECK(ClearRunMru(false, &failed, sub.c_str()) == 4 && failed == 0);
    RegQueryInfoKeyW(k, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &cnt, nullptr, nullptr, nullptr, nullptr);
    CHECK(cnt == 0);
    CHECK(ClearRunMru(false, &failed, sub.c_str()) == 0);                 // already empty
    CHECK(ClearRunMru(false, &failed, L"Software\\BrowserCleanerTest_missing_key") == 0);
    RegCloseKey(k);
    RegDeleteKeyW(HKEY_CURRENT_USER, sub.c_str());
    Config d = DefaultConfig();
    CHECK(d.ItemChecked(L"runmru"));
}

static void TestRunClean() {
    g_sys = FakeSys();  // the checks at the end count only this test's runs
    std::wstring ud = g_root + L"\\ud", prof = ud + L"\\Default", tmp = g_root + L"\\tmpdir";
    Mk(ud); Mk(prof); Mk(prof + L"\\Cache"); Mk(prof + L"\\Cache\\sub"); Mk(prof + L"\\Network"); Mk(ud + L"\\ShaderCache");
    Mk(tmp); Mk(tmp + L"\\d1");
    Put(prof + L"\\Cache\\a.bin", std::string(5000, 'x'));
    Put(prof + L"\\Cache\\sub\\b.bin", std::string(3000, 'y'));
    Put(ud + L"\\ShaderCache\\s.bin", std::string(2000, 'z'));
    Put(prof + L"\\Login Data", "secret");
    Put(prof + L"\\Preferences", "{\"savefile\":{\"default_directory\":\"C:\\\\dl\"},\"profile\":{\"content_settings\":{\"exceptions\":{\"geolocation\":{\"https://a.com,*\":{\"setting\":1}}}}}}");
    Put(prof + L"\\History", "");
    Put(prof + L"\\Network\\Cookies", "");
    Put(tmp + L"\\old.txt", "old");
    Put(tmp + L"\\keep.keep", "keep");
    Put(tmp + L"\\d1\\f.txt", "nested");
    // age the temp files so minAge filter can be tested
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    u.QuadPart -= 48ull * 3600 * 10000000ull;
    FILETIME old; old.dwLowDateTime = u.LowPart; old.dwHighDateTime = u.HighPart;
    for (const wchar_t* f : {L"\\old.txt", L"\\keep.keep", L"\\d1\\f.txt"}) {
        HANDLE h = CreateFileW((tmp + f).c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        SetFileTime(h, nullptr, nullptr, &old);
        CloseHandle(h);
    }
    Put(tmp + L"\\new.txt", "new");  // recent

    CHECK(SqlRun(prof + L"\\History", {"CREATE TABLE urls(id)", "CREATE TABLE visits(id)", "CREATE TABLE downloads(id)",
                                       "INSERT INTO urls VALUES(1)", "INSERT INTO visits VALUES(1)", "INSERT INTO downloads VALUES(1)"}, false).st == SqlStatus::Ok);
    CHECK(SqlRun(prof + L"\\Network\\Cookies", {"CREATE TABLE cookies(host_key)", "INSERT INTO cookies VALUES('keep.com')",
                                               "INSERT INTO cookies VALUES('.keep.com')", "INSERT INTO cookies VALUES('www.keep.com')",
                                               "INSERT INTO cookies VALUES('.other.com')"}, false).st == SqlStatus::Ok);

    Config cfg = FixtureCfg(ud, tmp);
    cfg.excludes = {L"*.keep"};

    // progress: monotonic, starts at 0, ends at 100
    {
        std::vector<int> seen;
        Options po; po.dryRun = true;
        RunFx(cfg, po, nullptr, nullptr, [&](int p) { seen.push_back(p); });
        bool mono = !seen.empty() && seen.front() == 0 && seen.back() == 100;
        for (size_t i = 1; i < seen.size(); i++) if (seen[i] < seen[i - 1]) mono = false;
        CHECK(mono && seen.size() > 2);
    }

    // dry run changes nothing
    Options dry; dry.dryRun = true;
    Summary sd = RunFx(cfg, dry, nullptr);
    CHECK(sd.bytes >= 5000 + 3000 + 2000 && sd.files >= 3);
    CHECK(IsFileW(prof + L"\\Cache\\a.bin") && IsFileW(tmp + L"\\old.txt") && Count(prof + L"\\History", "SELECT COUNT(*) FROM urls") == 1);

    // a saved "preview only" wins over the options
    cfg.dryRun = true;
    RunFx(cfg, Options(), nullptr);
    CHECK(IsFileW(prof + L"\\Cache\\a.bin") && IsFileW(tmp + L"\\old.txt"));
    cfg.dryRun = false;

    // real run: cookies + passwords unchecked
    Summary s = RunFx(cfg, Options(), nullptr);
    CHECK(s.failed == 0);
    CHECK(!PathExistsW(prof + L"\\Cache") && !PathExistsW(ud + L"\\ShaderCache"));
    CHECK(IsFileW(prof + L"\\Login Data"));  // passwords default off
    CHECK(Count(prof + L"\\History", "SELECT COUNT(*) FROM urls") == 0);
    CHECK(Count(prof + L"\\History", "SELECT COUNT(*) FROM downloads") == 0);
    CHECK(Count(prof + L"\\Network\\Cookies", "SELECT COUNT(*) FROM cookies") == 4);  // cookies default off
    std::string pref = Get(prof + L"\\Preferences");
    CHECK(pref.find("default_directory") == std::string::npos);
    CHECK(pref.find("\"geolocation\":{}") != std::string::npos);
    CHECK(!IsFileW(tmp + L"\\old.txt"));
    CHECK(IsFileW(tmp + L"\\keep.keep"));   // excluded
    CHECK(IsFileW(tmp + L"\\new.txt"));     // younger than minAgeHours
    CHECK(!PathExistsW(tmp + L"\\d1"));     // emptied + old dir removed
    CHECK(IsDirW(tmp));                     // root kept
    CHECK(!IsFileW(prof + L"\\History.tmp"));

    // cookies + passwords on, whitelist keep.com
    cfg.SetItem(L"cookies", true);
    cfg.SetItem(L"passwords", true);
    cfg.cookieWhitelist = {L"keep.com"};
    Summary s2 = RunFx(cfg, Options(), nullptr);
    CHECK(s2.failed == 0);
    CHECK(!IsFileW(prof + L"\\Login Data"));
    CHECK(Count(prof + L"\\Network\\Cookies", "SELECT COUNT(*) FROM cookies") == 3);
    CHECK(Count(prof + L"\\Network\\Cookies", "SELECT COUNT(*) FROM cookies WHERE host_key='.other.com'") == 0);

    // an entry that is not understood: no cookie is deleted, the run counts a failure
    cfg.cookieWhitelist = {L"keep.com", L"*"};
    Summary s3 = RunFx(cfg, Options(), nullptr);
    CHECK(s3.failed == 1);
    CHECK(SummaryLine(s3, false).find(L"\u767D\u540D\u55AE") != std::wstring::npos);
    CHECK(Count(prof + L"\\Network\\Cookies", "SELECT COUNT(*) FROM cookies") == 3);
    cfg.cookieWhitelist = {L"https://www.keep.com/login"};
    RunFx(cfg, Options(), nullptr);
    CHECK(Count(prof + L"\\Network\\Cookies", "SELECT COUNT(*) FROM cookies") == 2);

    // --skip-temp / --include-temp overrides + only filter
    Mk(tmp + L"\\d2");
    Put(tmp + L"\\x.txt", "x");
    {
        HANDLE h = CreateFileW((tmp + L"\\x.txt").c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        SetFileTime(h, nullptr, nullptr, &old);
        CloseHandle(h);
    }
    Options st; st.skipTemp = true;
    RunFx(cfg, st, nullptr);
    CHECK(IsFileW(tmp + L"\\x.txt"));
    Options only; only.only = {L"fixture"};
    cfg.SetItem(L"temp", false);
    RunFx(cfg, only, nullptr);
    CHECK(IsFileW(tmp + L"\\x.txt"));  // temp item off
    Options inc; inc.includeTemp = true; inc.only = {L"temp"};
    RunFx(cfg, inc, nullptr);
    CHECK(!IsFileW(tmp + L"\\x.txt"));

    // dangerous temp path refused
    Config bad = FixtureCfg(ud, L"C:\\");
    Summary sb = RunFx(bad, Options(), nullptr);
    CHECK(sb.skipped >= 1);
    CHECK(g_sys.clipEmptied == 0 && g_sys.binEmptied == 0);
}

static void TestSystemTargets() {
    Config cfg = FixtureCfg(g_root + L"\\no_ud", g_root + L"\\no_tmp");
    cfg.SetItem(L"temp", false);
    cfg.SetItem(L"clipboard", true);
    cfg.SetItem(L"recyclebin", true);

    // preview, asked for by the options or saved in the config: nothing is emptied
    g_sys = FakeSys();
    Options dry; dry.dryRun = true;
    Summary s = RunFx(cfg, dry, nullptr);
    CHECK(g_sys.clipEmptied == 0 && g_sys.binEmptied == 0);
    CHECK(s.bytes == 4096 && s.files == 3 && s.dbOps == 1 && s.failed == 0);
    g_sys = FakeSys();
    cfg.dryRun = true;
    RunFx(cfg, Options(), nullptr);
    CHECK(g_sys.clipEmptied == 0 && g_sys.binEmptied == 0);
    cfg.dryRun = false;

    g_sys = FakeSys();
    s = RunFx(cfg, Options(), nullptr);
    CHECK(g_sys.clipEmptied == 1 && g_sys.binEmptied == 1);
    CHECK(s.bytes == 4096 && s.files == 3 && s.dbOps == 1 && s.skipped == 0 && s.failed == 0);
    s = RunFx(cfg, Options(), nullptr);  // both already empty
    CHECK(g_sys.clipEmptied == 1 && g_sys.binEmptied == 1);
    CHECK(s.bytes == 0 && s.files == 0 && s.dbOps == 0 && s.failed == 0);

    auto binCase = [&](HRESULT emptyHr, uint64_t leftItems, uint64_t leftBytes) {
        g_sys = FakeSys();
        g_sys.emptyHr = emptyHr; g_sys.leftItems = leftItems; g_sys.leftBytes = leftBytes;
        return RunFx(cfg, Options(), nullptr);
    };
    s = binCase(E_FAIL, 3, 4096);
    CHECK(s.files == 0 && s.bytes == 0 && s.failed == 1);
    s = binCase(E_FAIL, 1, 1024);
    CHECK(s.files == 2 && s.bytes == 3072 && s.failed == 1);
    s = binCase(E_FAIL, 0, 0);
    CHECK(s.files == 3 && s.failed == 0);
    s = binCase(S_OK, 1, 1024);
    CHECK(s.files == 2 && s.skipped == 1 && s.failed == 0);

    g_sys = FakeSys();
    g_sys.queryHr = E_FAIL;
    s = RunFx(cfg, Options(), nullptr);
    CHECK(g_sys.binEmptied == 0 && s.files == 0 && s.failed == 1);
    g_sys = FakeSys();
    g_sys.clipErr = ERROR_ACCESS_DENIED;
    s = RunFx(cfg, Options(), nullptr);
    CHECK(s.skipped == 1 && s.failed == 0 && s.dbOps == 0);
    g_sys = FakeSys();
    g_sys.clipErr = ERROR_INVALID_HANDLE;
    s = RunFx(cfg, Options(), nullptr);
    CHECK(s.failed == 1);

    // the only filter picks targets even when the items are unticked
    Config off = cfg;
    off.SetItem(L"clipboard", false);
    off.SetItem(L"recyclebin", false);
    Options only;
    g_sys = FakeSys();
    only.only = {L"recyclebin"};
    RunFx(off, only, nullptr);
    CHECK(g_sys.binEmptied == 1 && g_sys.clipEmptied == 0);
    g_sys = FakeSys();
    only.only = {L"clipboard"};
    RunFx(off, only, nullptr);
    CHECK(g_sys.clipEmptied == 1 && g_sys.binEmptied == 0);
    g_sys = FakeSys();
    only.only = {L"fixture"};
    RunFx(cfg, only, nullptr);
    CHECK(g_sys.clipEmptied == 0 && g_sys.binEmptied == 0);

    g_sys = FakeSys();
    std::atomic<bool> cancel(true);
    RunFx(cfg, Options(), nullptr, &cancel);
    CHECK(g_sys.clipEmptied == 0 && g_sys.binEmptied == 0);

    g_sys = FakeSys();
    std::vector<int> seen;
    RunFx(cfg, Options(), nullptr, nullptr, [&](int p) { seen.push_back(p); });
    bool mono = !seen.empty() && seen.front() == 0 && seen.back() == 100;
    for (size_t i = 1; i < seen.size(); i++) if (seen[i] < seen[i - 1]) mono = false;
    CHECK(mono);
}


// ---- child process helpers for the close-process tests ----
static LRESULT CALLBACK ChildProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CLOSE) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}
static int ChildWindow() {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = ChildProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"BcFixtureWnd";
    RegisterClassW(&wc);
    CreateWindowExW(0, wc.lpszClassName, L"fixture", WS_OVERLAPPED, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    return 0;
}
static HANDLE Spawn(const std::wstring& exeCopy, const wchar_t* mode) {
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    CopyFileW(self, exeCopy.c_str(), FALSE);
    std::wstring cmd = L"\"" + exeCopy + L"\" " + mode;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return nullptr;
    CloseHandle(pi.hThread);
    Sleep(900);  // let the child create its window
    return pi.hProcess;
}
static void TestKill() {
    // graceful: WM_CLOSE ends the child before the timeout
    std::wstring a = g_root + L"\\bc_fixture_w.exe";
    HANDLE ha = Spawn(a, L"--child-window");
    CHECK(ha != nullptr && IsProcessRunning(L"bc_fixture_w.exe"));
    CloseResult r = CloseProcessesByName(L"bc_fixture_w.exe", 4000, 3000);
    CHECK(r.found == 1 && r.graceful == 1 && r.forced == 0 && r.failed == 0);
    CHECK(!IsProcessRunning(L"bc_fixture_w.exe"));
    if (ha) CloseHandle(ha);
    // forced: no window, must be terminated after the graceful timeout
    std::wstring b = g_root + L"\\bc_fixture_s.exe";
    HANDLE hb = Spawn(b, L"--child-sleep");
    CHECK(hb != nullptr && IsProcessRunning(L"bc_fixture_s.exe"));
    CloseResult r2 = CloseProcessesByName(L"bc_fixture_s.exe", 300, 3000);
    CHECK(r2.found == 1 && r2.graceful == 0 && r2.forced == 1 && r2.failed == 0);
    CHECK(!IsProcessRunning(L"bc_fixture_s.exe"));
    if (hb) CloseHandle(hb);
    // RunClean kills a running fixture "browser" before cleaning
    std::wstring ud = g_root + L"\\ud2", prof = ud + L"\\Default", tmp = g_root + L"\\tmp2";
    Mk(ud); Mk(prof); Mk(prof + L"\\Cache"); Mk(tmp);
    Put(prof + L"\\Cache\\a.bin", "data");
    std::wstring c = g_root + L"\\bc_fixture_k.exe";
    HANDLE hc = Spawn(c, L"--child-window");
    Config cfg = FixtureCfg(ud, tmp);
    cfg.customs[0].exe = L"bc_fixture_k.exe";
    cfg.killBrowsers = true;
    Options keep; keep.noKill = true;
    RunFx(cfg, keep, nullptr);
    CHECK(IsProcessRunning(L"bc_fixture_k.exe"));  // --no-kill leaves it alone
    Summary s = RunFx(cfg, Options(), nullptr);
    CHECK(!IsProcessRunning(L"bc_fixture_k.exe"));
    CHECK(!PathExistsW(prof + L"\\Cache") && s.failed == 0);
    if (hc) CloseHandle(hc);
}

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "--child-window") == 0) return ChildWindow();
    if (argc > 1 && strcmp(argv[1], "--child-sleep") == 0) { Sleep(120000); return 0; }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_root = std::wstring(tmp) + L"bc_test_" + std::to_wstring(GetCurrentProcessId());
    RmTree(g_root);
    Mk(g_root);

    TestFormat();
    TestWildcard();
    TestDanger();
    TestJson();
    TestCookieSql();
    TestCleanLock();
    TestConfig();
    TestConfigMerge();
    TestSql();
    TestProcess();
    TestSchtasks();
    TestRunMru();
    TestSystemTargets();
    TestRunClean();
    TestKill();

    RmTree(g_root);
    printf("%d passed, %d failed\n", g_pass, g_fail);
    if (g_fail == 0) printf("ALL PASSED\n");
    return g_fail == 0 ? 0 : 1;
}
