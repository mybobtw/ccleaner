#include "cleaner.h"
#include "process.h"
#include "sqlite_helper.h"
#include "util.h"
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <cstdio>
#include <cwchar>

#pragma comment(lib, "normaliz.lib")

namespace {

enum class Op { File, Dir, Sql, Cookies, JsonKey, JsonObj, PrefLine, Vacuum };
enum class Scope { Profile, Root };
constexpr int C = 1, F = 2;  // chromium / firefox

struct Tgt {
    const wchar_t* item;
    int kind;
    Scope scope;
    Op op;
    const wchar_t* path;
    const char* a;
    const char* b;
};

#define P Scope::Profile
#define R Scope::Root
const Tgt kTargets[] = {
    // metered temp files (GPU / shader caches)
    {L"metered", C, P, Op::Dir, L"GPUCache", nullptr, nullptr},
    {L"metered", C, P, Op::Dir, L"DawnCache", nullptr, nullptr},
    {L"metered", C, P, Op::Dir, L"DawnGraphiteCache", nullptr, nullptr},
    {L"metered", C, P, Op::Dir, L"DawnWebGPUCache", nullptr, nullptr},
    {L"metered", C, R, Op::Dir, L"ShaderCache", nullptr, nullptr},
    {L"metered", C, R, Op::Dir, L"GrShaderCache", nullptr, nullptr},
    {L"metered", C, R, Op::Dir, L"GraphiteDawnCache", nullptr, nullptr},
    {L"metered", F, P, Op::Dir, L"shader-cache", nullptr, nullptr},
    {L"metered", F, P, Op::Dir, L"startupCache", nullptr, nullptr},
    {L"metered", F, P, Op::Dir, L"jumpListCache", nullptr, nullptr},
    // history
    {L"history", C, P, Op::File, L"Visited Links", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Top Sites", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Top Sites-journal", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Shortcuts", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Shortcuts-journal", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Network Action Predictor", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Network Action Predictor-journal", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Favicons", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Favicons-journal", nullptr, nullptr},
    {L"history", C, P, Op::File, L"Archived History", nullptr, nullptr},
    {L"history", C, P, Op::Sql, L"History",
     "DELETE FROM urls|DELETE FROM visits|DELETE FROM visit_source|DELETE FROM keyword_search_terms|"
     "DELETE FROM segments|DELETE FROM segment_usage", nullptr},
    {L"history", F, P, Op::Sql, L"places.sqlite",
     "DELETE FROM moz_historyvisits|DELETE FROM moz_inputhistory|"
     "DELETE FROM moz_places WHERE id NOT IN (SELECT fk FROM moz_bookmarks WHERE fk IS NOT NULL)|"
     "DELETE FROM moz_origins WHERE id NOT IN (SELECT origin_id FROM moz_places)", nullptr},
    // cache
    {L"cache", C, P, Op::Dir, L"Cache", nullptr, nullptr},
    {L"cache", C, P, Op::Dir, L"Code Cache", nullptr, nullptr},
    {L"cache", C, P, Op::Dir, L"Service Worker\\CacheStorage", nullptr, nullptr},
    {L"cache", C, P, Op::Dir, L"Service Worker\\ScriptCache", nullptr, nullptr},
    {L"cache", F, P, Op::Dir, L"cache2", nullptr, nullptr},
    {L"cache", F, P, Op::Dir, L"OfflineCache", nullptr, nullptr},
    // session
    {L"session", C, P, Op::Dir, L"Sessions", nullptr, nullptr},
    {L"session", C, P, Op::Dir, L"Session Storage", nullptr, nullptr},
    {L"session", C, P, Op::File, L"Current Session", nullptr, nullptr},
    {L"session", C, P, Op::File, L"Current Tabs", nullptr, nullptr},
    {L"session", C, P, Op::File, L"Last Session", nullptr, nullptr},
    {L"session", C, P, Op::File, L"Last Tabs", nullptr, nullptr},
    {L"session", F, P, Op::File, L"sessionstore.jsonlz4", nullptr, nullptr},
    {L"session", F, P, Op::File, L"sessionstore.js", nullptr, nullptr},
    {L"session", F, P, Op::File, L"sessionCheckpoints.json", nullptr, nullptr},
    {L"session", F, P, Op::Dir, L"sessionstore-backups", nullptr, nullptr},
    // site preferences
    {L"siteprefs", C, P, Op::Dir, L"Local Storage", nullptr, nullptr},
    {L"siteprefs", C, P, Op::Dir, L"IndexedDB", nullptr, nullptr},
    {L"siteprefs", C, P, Op::Dir, L"databases", nullptr, nullptr},
    {L"siteprefs", C, P, Op::Dir, L"File System", nullptr, nullptr},
    {L"siteprefs", F, P, Op::Sql, L"content-prefs.sqlite", "DELETE FROM prefs|DELETE FROM groups", nullptr},
    {L"siteprefs", F, P, Op::Sql, L"webappsstore.sqlite", "DELETE FROM webappsstore2", nullptr},
    // crash reports
    {L"crash", C, R, Op::Dir, L"Crashpad\\reports", nullptr, nullptr},
    {L"crash", C, R, Op::Dir, L"Crashpad\\pending", nullptr, nullptr},
    {L"crash", C, R, Op::Dir, L"Crashpad\\attachments", nullptr, nullptr},
    {L"crash", F, R, Op::Dir, L"Crash Reports\\pending", nullptr, nullptr},
    {L"crash", F, R, Op::Dir, L"Crash Reports\\submitted", nullptr, nullptr},
    // geolocation
    {L"geoloc", C, P, Op::JsonObj, L"Preferences", "geolocation", nullptr},
    {L"geoloc", F, P, Op::Sql, L"permissions.sqlite",
     "DELETE FROM moz_perms WHERE type='geo'|DELETE FROM moz_hosts WHERE type='geo'", nullptr},
    // download history
    {L"downloads", C, P, Op::Sql, L"History",
     "DELETE FROM downloads|DELETE FROM downloads_url_chains|DELETE FROM downloads_slices", nullptr},
    {L"downloads", F, P, Op::Sql, L"places.sqlite",
     "DELETE FROM moz_annos WHERE anno_attribute_id IN (SELECT id FROM moz_anno_attributes WHERE name LIKE 'downloads/%')", nullptr},
    {L"downloads", F, P, Op::File, L"downloads.json", nullptr, nullptr},
    // last download location
    {L"lastdl", C, P, Op::JsonKey, L"Preferences", "savefile", "default_directory"},
    {L"lastdl", C, P, Op::JsonKey, L"Preferences", "selectfile", "last_directory"},
    {L"lastdl", F, P, Op::PrefLine, L"prefs.js", "browser.download.lastDir", nullptr},
    // passwords (default off)
    {L"passwords", C, P, Op::File, L"Login Data", nullptr, nullptr},
    {L"passwords", C, P, Op::File, L"Login Data-journal", nullptr, nullptr},
    {L"passwords", C, P, Op::File, L"Login Data For Account", nullptr, nullptr},
    {L"passwords", C, P, Op::File, L"Login Data For Account-journal", nullptr, nullptr},
    {L"passwords", F, P, Op::File, L"logins.json", nullptr, nullptr},
    {L"passwords", F, P, Op::File, L"logins-backup.json", nullptr, nullptr},
    {L"passwords", F, P, Op::File, L"signons.sqlite", nullptr, nullptr},
    // form info (default off)
    {L"forms", C, P, Op::Sql, L"Web Data",
     "DELETE FROM autofill|DELETE FROM autofill_profiles|DELETE FROM autofill_profile_names|"
     "DELETE FROM autofill_profile_emails|DELETE FROM autofill_profile_phones|DELETE FROM autofill_profile_addresses", nullptr},
    {L"forms", F, P, Op::Sql, L"formhistory.sqlite", "DELETE FROM moz_formhistory", nullptr},
    // bookmark backups (default off)
    {L"bookmarkbak", C, P, Op::File, L"Bookmarks.bak", nullptr, nullptr},
    {L"bookmarkbak", F, P, Op::Dir, L"bookmarkbackups", nullptr, nullptr},
    // cookies (default off; whitelist applies)
    {L"cookies", C, P, Op::Cookies, L"Network\\Cookies", nullptr, nullptr},
    {L"cookies", C, P, Op::Cookies, L"Cookies", nullptr, nullptr},
    {L"cookies", F, P, Op::Cookies, L"cookies.sqlite", nullptr, nullptr},
    // compact (VACUUM)
    {L"compact", C, P, Op::Vacuum, L"History", nullptr, nullptr},
    {L"compact", C, P, Op::Vacuum, L"Favicons", nullptr, nullptr},
    {L"compact", C, P, Op::Vacuum, L"Top Sites", nullptr, nullptr},
    {L"compact", C, P, Op::Vacuum, L"Web Data", nullptr, nullptr},
    {L"compact", C, P, Op::Vacuum, L"Shortcuts", nullptr, nullptr},
    {L"compact", C, P, Op::Vacuum, L"Network\\Cookies", nullptr, nullptr},
    {L"compact", F, P, Op::Vacuum, L"places.sqlite", nullptr, nullptr},
    {L"compact", F, P, Op::Vacuum, L"favicons.sqlite", nullptr, nullptr},
    {L"compact", F, P, Op::Vacuum, L"cookies.sqlite", nullptr, nullptr},
    {L"compact", F, P, Op::Vacuum, L"formhistory.sqlite", nullptr, nullptr},
    {L"compact", F, P, Op::Vacuum, L"content-prefs.sqlite", nullptr, nullptr},
    {L"compact", F, P, Op::Vacuum, L"webappsstore.sqlite", nullptr, nullptr},
    {L"compact", F, P, Op::Vacuum, L"permissions.sqlite", nullptr, nullptr},
};
#undef P
#undef R

struct Ctx {
    Summary* s = nullptr;
    bool dry = false;
    const std::atomic<bool>* cancel = nullptr;
    const LogFn* log = nullptr;
    bool filter = false;
    uint64_t cutoff = 0;
    const std::vector<std::wstring>* excl = nullptr;
    const Config* cfg = nullptr;
    bool sqlLibWarned = false;
    std::function<void()> unit;  // called once per top-level entry (temp phase only)
};

uint64_t FtU64(const FILETIME& f) { return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; }
bool Cancelled(const Ctx& c) { return c.cancel && c.cancel->load(); }
void Say(const Ctx& c, const std::wstring& m) { if (c.log && *c.log) (*c.log)(m); }

bool IsLockLike(DWORD e) {
    return e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION || e == ERROR_ACCESS_DENIED;
}

void DelFileInfo(Ctx& c, const std::wstring& p, uint64_t size, DWORD attr) {
    if (c.dry) { c.s->bytes += size; c.s->files++; return; }
    if (attr & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), attr & ~FILE_ATTRIBUTE_READONLY);
    if (DeleteFileW(p.c_str())) { c.s->bytes += size; c.s->files++; return; }
    DWORD e = GetLastError();
    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return;
    if (IsLockLike(e)) c.s->skipped++;
    else c.s->failed++;
}

void DelFileTop(Ctx& c, const std::wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return;
    if (d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return;
    DelFileInfo(c, p, ((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow, d.dwFileAttributes);
}

bool Excluded(const Ctx& c, const std::wstring& name, const std::wstring& full) {
    if (!c.excl) return false;
    for (auto& pat : *c.excl) if (WildcardMatch(pat, name) || WildcardMatch(pat, full)) return true;
    return false;
}

// Deletes everything below dir. Reparse points (junctions / symlinks) are never followed.
void DelTree(Ctx& c, const std::wstring& dir, bool keepRoot, int depth = 0) {
    if (Cancelled(c)) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                                FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        if (depth == 0 && c.unit) c.unit();
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        std::wstring full = dir + L"\\" + name;
        if (c.filter && Excluded(c, name, full)) continue;
        bool old = !c.filter || FtU64(fd.ftLastWriteTime) <= c.cutoff;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            DelTree(c, full, false, depth + 1);
            if (!c.dry && old) RemoveDirectoryW(full.c_str());  // non-empty => silently kept
        } else if (old) {
            DelFileInfo(c, full, ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow, fd.dwFileAttributes);
        }
    } while (FindNextFileW(h, &fd) && !Cancelled(c));
    FindClose(h);
    if (!keepRoot && !c.dry) RemoveDirectoryW(dir.c_str());
}

void DelDirTop(Ctx& c, const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) || (a & FILE_ATTRIBUTE_REPARSE_POINT)) return;
    DelTree(c, p, false);
}

std::vector<std::string> SplitBar(const char* s) {
    std::vector<std::string> v;
    std::string cur;
    for (; s && *s; s++) {
        if (*s == '|') { v.push_back(cur); cur.clear(); }
        else cur += *s;
    }
    if (!cur.empty()) v.push_back(cur);
    return v;
}

void DoSql(Ctx& c, const std::wstring& db, const std::vector<std::string>& stmts, bool vacuum) {
    if (!IsFileW(db)) return;
    if (c.dry) { c.s->dbOps++; return; }
    if (!SqlLibAvailable()) {
        c.s->failed++;
        if (!c.sqlLibWarned) { c.sqlLibWarned = true; Say(c, L"  [錯誤] 無法載入 winsqlite3.dll，略過資料庫操作"); }
        return;
    }
    uint64_t before = FileSizeW(db);
    SqlOutcome o = SqlRun(db, stmts, vacuum);
    switch (o.st) {
        case SqlStatus::Ok: {
            uint64_t after = FileSizeW(db);
            c.s->dbOps++;
            if (before > after) c.s->bytes += before - after;
            break;
        }
        case SqlStatus::Locked: c.s->skipped++; break;
        case SqlStatus::Failed:
            c.s->failed++;
            Say(c, L"  [錯誤] " + db + L": " + FromUtf8(o.err));
            break;
        case SqlStatus::Missing: break;
    }
}

bool ReadAll(const std::wstring& p, std::string& out, DWORD& err) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = GetLastError(); return false; }
    LARGE_INTEGER sz;
    GetFileSizeEx(h, &sz);
    out.assign((size_t)sz.QuadPart, '\0');
    DWORD got = 0;
    bool ok = sz.QuadPart == 0 || ReadFile(h, &out[0], (DWORD)sz.QuadPart, &got, nullptr);
    CloseHandle(h);
    out.resize(got);
    err = ok ? 0 : GetLastError();
    return ok;
}

bool WriteAtomic(const std::wstring& p, const std::string& data) {
    std::wstring tmp = p + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = data.empty() || WriteFile(h, data.data(), (DWORD)data.size(), &put, nullptr);
    CloseHandle(h);
    if (ok && MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}

void EditTextFile(Ctx& c, const std::wstring& p, const std::function<std::string(const std::string&)>& fn) {
    if (!IsFileW(p)) return;
    std::string in;
    DWORD err = 0;
    if (!ReadAll(p, in, err)) { if (IsLockLike(err)) c.s->skipped++; else c.s->failed++; return; }
    std::string out = fn(in);
    if (out == in) return;
    if (c.dry) { c.s->dbOps++; return; }
    if (WriteAtomic(p, out)) {
        c.s->dbOps++;
        if (in.size() > out.size()) c.s->bytes += in.size() - out.size();
    } else {
        c.s->skipped++;
    }
}

void ApplyTarget(Ctx& c, const Tgt& t, const std::wstring& base, bool firefox) {
    std::wstring p = JoinPath(base, t.path);
    switch (t.op) {
        case Op::File: DelFileTop(c, p); break;
        case Op::Dir: DelDirTop(c, p); break;
        case Op::Sql: DoSql(c, p, SplitBar(t.a), false); break;
        case Op::Vacuum: DoSql(c, p, {}, true); break;
        case Op::Cookies: {
            std::string sql = BuildCookieSql(c.cfg->cookieWhitelist, firefox);
            if (!sql.empty()) DoSql(c, p, {sql}, false);  // empty: reported once in RunClean
            break;
        }
        case Op::JsonKey: {
            std::string objKey = t.a, key = t.b;
            EditTextFile(c, p, [&](const std::string& in) { return JsonRemoveStringKey(in, objKey, key); });
            break;
        }
        case Op::JsonObj: {
            std::string key = t.a;
            EditTextFile(c, p, [&](const std::string& in) { return JsonEmptyObject(in, key); });
            break;
        }
        case Op::PrefLine: {
            std::string needle = t.a;
            EditTextFile(c, p, [&](const std::string& in) { return RemovePrefLines(in, needle); });
            break;
        }
    }
}

std::wstring ItemLabel(const wchar_t* id) {
    for (auto& d : kItemDefs) if (wcscmp(d.id, id) == 0) return d.label;
    return id;
}

std::wstring MakeId(const std::wstring& name) {
    std::wstring r = ToLowerW(name);
    for (auto& ch : r) if (ch == L' ') ch = L'_';
    return r;
}

bool InList(const std::vector<std::wstring>& v, const std::wstring& id) {
    for (auto& s : v) if (_wcsicmp(s.c_str(), id.c_str()) == 0) return true;
    return false;
}

}  // namespace

// ---------------------------------------------------------------- public helpers

std::wstring FormatBytes(uint64_t b) {
    static const wchar_t* u[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
    double v = (double)b;
    int i = 0;
    while (v >= 1024.0 && i < 4) { v /= 1024.0; i++; }
    wchar_t buf[64];
    if (i == 0) swprintf(buf, 64, L"%llu B", (unsigned long long)b);
    else swprintf(buf, 64, L"%.2f %ls", v, u[i]);
    return buf;
}

bool WildcardMatch(const std::wstring& p, const std::wstring& s) {
    size_t pi = 0, si = 0, star = std::wstring::npos, mark = 0;
    while (si < s.size()) {
        if (pi < p.size() && p[pi] == L'*') { star = pi++; mark = si; }
        else if (pi < p.size() && (p[pi] == L'?' || towlower(p[pi]) == towlower(s[si]))) { pi++; si++; }
        else if (star != std::wstring::npos) { pi = star + 1; si = ++mark; }
        else return false;
    }
    while (pi < p.size() && p[pi] == L'*') pi++;
    return pi == p.size();
}

std::wstring ExpandEnv(const std::wstring& s) {
    DWORD n = ExpandEnvironmentStringsW(s.c_str(), nullptr, 0);
    if (n == 0) return s;
    std::wstring r(n, L'\0');
    n = ExpandEnvironmentStringsW(s.c_str(), &r[0], n);
    if (n == 0) return s;
    r.resize(n - 1);
    return r;
}

HANDLE TryCleanLock(const wchar_t* name) {
    HANDLE h = CreateMutexW(nullptr, FALSE, name);
    if (h && GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(h); h = nullptr; }
    return h;
}

namespace {
// Absolute long form. GetFullPathName resolves '/', '.', '..' and trailing dots; opening the folder also resolves
// 8.3 names, junctions and SUBST drives (skipped when it cannot be opened).
std::wstring CanonPath(const std::wstring& path) {
    std::wstring buf(32768, L'\0');
    const DWORD cap = (DWORD)buf.size();
    DWORD n = GetFullPathNameW(path.c_str(), cap, &buf[0], nullptr);
    std::wstring p = buf.substr(0, n < cap ? n : 0);
    HANDLE h = CreateFileW(p.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        n = GetFinalPathNameByHandleW(h, &buf[0], cap, VOLUME_NAME_DOS);
        CloseHandle(h);
        if (n > 0 && n < cap) p = buf.substr(0, n);
        if (p.compare(0, 4, L"\\\\?\\") == 0) p.erase(0, 4);
    }
    while (p.size() > 3 && p.back() == L'\\') p.pop_back();
    return p;
}
// p is root itself or something below it
bool IsUnder(const std::wstring& p, const std::wstring& root) {
    return _wcsnicmp(p.c_str(), root.c_str(), root.size()) == 0 && (p.size() == root.size() || p[root.size()] == L'\\');
}
}  // namespace

bool IsDangerousRoot(const std::wstring& path) {
    std::wstring raw = path;
    while (raw.size() > 3 && (raw.back() == L'\\' || raw.back() == L'/')) raw.pop_back();
    if (raw.size() <= 3) return true;  // "C:" "C:\" or empty; "C:" must not be resolved to the current directory
    const std::wstring p = CanonPath(path);
    if (p.size() <= 3) return true;
    if (IsUnder(p, CanonPath(ExpandEnv(L"%SystemRoot%\\Temp")))) return false;
    // system trees: the folder and everything below it
    for (const wchar_t* v : {L"%SystemRoot%", L"%ProgramFiles%", L"%ProgramFiles(x86)%"}) {
        std::wstring e = ExpandEnv(v);
        if (e != v && IsUnder(p, CanonPath(e))) return true;
    }
    // user and shared data: the folder itself and anything above it
    std::vector<std::wstring> keep;
    for (const wchar_t* v : {L"%USERPROFILE%", L"%PUBLIC%", L"%ProgramData%", L"%APPDATA%", L"%LOCALAPPDATA%",
                             L"%USERPROFILE%\\AppData\\LocalLow", L"%OneDrive%", L"%USERPROFILE%\\Desktop",
                             L"%USERPROFILE%\\Documents", L"%USERPROFILE%\\Downloads", L"%USERPROFILE%\\Pictures",
                             L"%USERPROFILE%\\Music", L"%USERPROFILE%\\Videos"}) {
        std::wstring e = ExpandEnv(v);
        if (e != v) keep.push_back(e);
    }
    // the same folders when redirected (OneDrive, another drive)
    for (int id : {CSIDL_DESKTOPDIRECTORY, CSIDL_PERSONAL, CSIDL_MYPICTURES, CSIDL_MYMUSIC, CSIDL_MYVIDEO}) {
        wchar_t buf[MAX_PATH];
        if (SHGetFolderPathW(nullptr, id, nullptr, SHGFP_TYPE_CURRENT, buf) == S_OK) keep.push_back(buf);
    }
    for (auto& k : keep) if (IsUnder(CanonPath(k), p)) return true;
    return false;
}

// ---------------------------------------------------------------- text editors

namespace {
// s[i] == '"'; returns index just after the closing quote (or s.size()).
size_t SkipStr(const std::string& s, size_t i) {
    i++;
    while (i < s.size()) {
        if (s[i] == '\\') i += 2;
        else if (s[i] == '"') return i + 1;
        else i++;
    }
    return s.size();
}
}  // namespace

std::string JsonRemoveStringKey(const std::string& t, const std::string& objKey, const std::string& key) {
    std::string out = t;
    const std::string pat = "\"" + objKey + "\":{";
    size_t from = 0;
    for (;;) {
        size_t at = out.find(pat, from);
        if (at == std::string::npos) break;
        size_t i = at + pat.size();
        size_t objEnd = std::string::npos;
        int depth = 1;
        size_t removeFrom = 0, removeTo = 0;
        bool found = false;
        while (i < out.size()) {
            char ch = out[i];
            if (ch == '"') {
                size_t e = SkipStr(out, i);
                if (depth == 1 && !found && e < out.size() && out[e] == ':' &&
                    out.compare(i + 1, key.size(), key) == 0 && i + 1 + key.size() == e - 1) {
                    size_t v = e + 1;
                    if (v < out.size() && out[v] == '"') {
                        size_t ve = SkipStr(out, v);
                        found = true;
                        removeFrom = i;
                        removeTo = ve;
                        i = ve;
                        continue;
                    }
                }
                i = e;
                continue;
            }
            if (ch == '{' || ch == '[') depth++;
            else if (ch == '}' || ch == ']') { depth--; if (depth == 0) { objEnd = i; break; } }
            i++;
        }
        if (found) {
            if (removeTo < out.size() && out[removeTo] == ',') removeTo++;
            else if (removeFrom > 0 && out[removeFrom - 1] == ',') removeFrom--;
            out.erase(removeFrom, removeTo - removeFrom);
            from = at + 1;
        } else {
            from = (objEnd == std::string::npos) ? at + 1 : objEnd;
        }
    }
    return out;
}

std::string JsonEmptyObject(const std::string& t, const std::string& key) {
    std::string out = t;
    const std::string pat = "\"" + key + "\":{";
    size_t from = 0;
    for (;;) {
        size_t at = out.find(pat, from);
        if (at == std::string::npos) break;
        size_t open = at + pat.size() - 1;
        size_t i = open + 1;
        int depth = 1;
        size_t close = std::string::npos;
        while (i < out.size()) {
            char ch = out[i];
            if (ch == '"') { i = SkipStr(out, i); continue; }
            if (ch == '{' || ch == '[') depth++;
            else if (ch == '}' || ch == ']') { depth--; if (depth == 0) { close = i; break; } }
            i++;
        }
        if (close == std::string::npos) break;
        out.replace(open, close - open + 1, "{}");
        from = open + 2;
    }
    return out;
}

std::string RemovePrefLines(const std::string& t, const std::string& needle) {
    std::string out;
    size_t pos = 0;
    const std::string pat = "user_pref(\"" + needle + "\"";
    while (pos < t.size()) {
        size_t e = t.find('\n', pos);
        size_t next = e == std::string::npos ? t.size() : e + 1;
        std::string line = t.substr(pos, next - pos);
        if (line.compare(0, pat.size(), pat) != 0) out += line;
        pos = next;
    }
    return out;
}

std::string NormalizeDomain(const std::wstring& entry) {
    const size_t npos = std::wstring::npos;
    std::wstring w = ToLowerW(entry);
    size_t p = w.find(L"://");
    if (p != npos) w.erase(0, p + 3);
    p = w.find_first_of(L"/?#");
    if (p != npos) w.erase(p);
    p = w.find(L':');  // port
    if (p != npos && p + 1 < w.size() && w.find_first_not_of(L"0123456789", p + 1) == npos) w.erase(p);
    while (!w.empty() && (w[0] == L'.' || w.compare(0, 2, L"*.") == 0)) w.erase(0, w[0] == L'.' ? 1 : 2);
    while (!w.empty() && w.back() == L'.') w.pop_back();
    if (std::any_of(w.begin(), w.end(), [](wchar_t ch) { return ch > 127; })) {
        // IdnToAscii (IDNA2003) maps these four differently from browsers: do not guess
        if (w.find_first_of(L"\u00DF\u03C2\u200C\u200D") != npos) return std::string();
        wchar_t a[256];
        int n = IdnToAscii(0, w.c_str(), (int)w.size(), a, 256);
        w.assign(a, n > 0 ? (size_t)n : 0);
    }
    std::string d;
    for (wchar_t ch : w) {
        bool ok = (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9') || ch == L'.' || ch == L'-' || ch == L'_';
        if (!ok) return std::string();
        d += (char)ch;
    }
    return d.find("..") == std::string::npos ? d : std::string();
}

std::string BuildCookieSql(const std::vector<std::wstring>& wl, bool firefox) {
    const std::string col = firefox ? "host" : "host_key";
    const size_t npos = std::string::npos;
    std::string cond;
    for (auto& w : wl) {
        const std::string d = NormalizeDomain(w);
        if (d.empty()) return std::string();
        if (!cond.empty()) cond += " OR ";
        cond += col + "='" + d + "' OR " + col + "='." + d + "' OR " + col + " LIKE '%." + d + "'";
        // a site also uses its parents' domain cookies: "www.google.com" needs ".google.com"
        for (size_t i = d.find('.'); i != npos && d.find('.', i + 1) != npos; i = d.find('.', i + 1))
            cond += " OR " + col + "='" + d.substr(i) + "'";
        // no dot ("google", "nas"): keep both the bare host and google.<anything>
        if (d.find('.') == npos) cond += " OR " + col + " LIKE '" + d + ".%' OR " + col + " LIKE '%." + d + ".%'";
    }
    std::string sql = std::string("DELETE FROM ") + (firefox ? "moz_cookies" : "cookies");
    if (!cond.empty()) sql += " WHERE NOT (" + cond + ")";
    return sql;
}

// ---------------------------------------------------------------- targets

std::vector<BrowserTarget> ResolveTargets(const Config& cfg) {
    std::vector<BrowserTarget> v;
    for (auto& d : kBrowserDefs) {
        BrowserTarget t;
        t.id = d.id; t.label = d.label; t.exe = d.exe; t.firefox = d.firefox;
        t.enabled = cfg.BrowserEnabled(d.id);
        t.roots.push_back(ExpandEnv(d.root));
        if (d.root2) t.roots.push_back(ExpandEnv(d.root2));
        v.push_back(t);
    }
    for (auto& cp : cfg.customs) {
        BrowserTarget t;
        t.id = MakeId(cp.name); t.label = cp.name; t.exe = cp.exe; t.firefox = cp.type == L"firefox";
        t.enabled = cp.enabled; t.custom = true;
        t.roots.push_back(ExpandEnv(cp.path));
        v.push_back(t);
    }
    return v;
}

std::vector<std::wstring> EnumProfiles(const BrowserTarget& t) {
    std::vector<std::wstring> out;
    for (auto& root : t.roots) {
        if (!IsDirW(root)) continue;
        std::wstring base = t.firefox ? JoinPath(root, L"Profiles") : root;
        if (!t.firefox && IsFileW(JoinPath(root, L"Preferences"))) out.push_back(root);
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileExW((base + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            std::wstring n = fd.cFileName;
            if (n == L"." || n == L"..") continue;
            bool take = t.firefox || n == L"Default" || n.compare(0, 8, L"Profile ") == 0;
            if (take) out.push_back(JoinPath(base, n));
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return out;
}

// ---------------------------------------------------------------- main run

int ClearRunMru(bool dryRun, int* failed, const wchar_t* subKey) {
    if (failed) *failed = 0;
    HKEY k = nullptr;
    const wchar_t* path = subKey ? subKey : L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\RunMRU";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &k) != ERROR_SUCCESS) return 0;
    std::vector<std::wstring> names;
    for (DWORD i = 0;; i++) {
        wchar_t nm[256];
        DWORD len = 256;
        LONG r = RegEnumValueW(k, i, nm, &len, nullptr, nullptr, nullptr, nullptr);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r == ERROR_SUCCESS) names.push_back(std::wstring(nm, len));
    }
    int n = 0;
    for (auto& nm : names) {
        if (dryRun) { n++; continue; }
        if (RegDeleteValueW(k, nm.c_str()) == ERROR_SUCCESS) n++;
        else if (failed) (*failed)++;
    }
    RegCloseKey(k);
    return n;
}

int CountEntries(const std::wstring& dir) {
    int n = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (wcscmp(fd.cFileName, L".") != 0 && wcscmp(fd.cFileName, L"..") != 0) n++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

namespace {
// The shell calls need COM; the GUI worker thread has not initialised it.
struct ComScope {
    HRESULT hr;
    ComScope() : hr(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComScope() { if (SUCCEEDED(hr)) CoUninitialize(); }
};

static SystemOps RealSystemOps() {
    SystemOps o;
    o.clipboardHasData = []() { return CountClipboardFormats() > 0; };
    o.emptyClipboard = []() -> DWORD {
        BOOL open = OpenClipboard(nullptr);
        for (int i = 1; !open && i < 10; i++) { Sleep(50); open = OpenClipboard(nullptr); }
        if (!open) {
            DWORD e = GetLastError();
            return e ? e : ERROR_ACCESS_DENIED;
        }
        DWORD e = 0;
        if (!EmptyClipboard()) {
            e = GetLastError();
            if (!e) e = ERROR_INVALID_FUNCTION;
        }
        CloseClipboard();
        return e;
    };
    o.queryBin = [](uint64_t& items, uint64_t& bytes) -> HRESULT {
        ComScope com;
        SHQUERYRBINFO q = {};
        q.cbSize = sizeof(q);
        HRESULT hr = SHQueryRecycleBinW(nullptr, &q);
        if (SUCCEEDED(hr)) { items = (uint64_t)q.i64NumItems; bytes = (uint64_t)q.i64Size; }
        return hr;
    };
    o.emptyBin = []() -> HRESULT {
        ComScope com;
        return SHEmptyRecycleBinW(nullptr, nullptr, SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND);
    };
    return o;
}
}  // namespace

Summary RunClean(const Config& cfg, const Options& opt, const LogFn& log, const std::atomic<bool>* cancel,
                 const ProgressFn& progress, const SystemOps* sys) {
    Summary s;
    ULONGLONG t0 = GetTickCount64();
    Ctx c;
    const bool dry = opt.dryRun || cfg.dryRun;  // a saved "preview only" always wins
    c.s = &s; c.dry = dry; c.cancel = cancel; c.log = &log; c.cfg = &cfg;
    const std::wstring tag = dry ? L"[預覽] " : L"";

    const SystemOps& ops = sys ? *sys : RealSystemOps();
    auto globalOn = [&](const wchar_t* id) { return opt.only.empty() ? cfg.ItemChecked(id) : InList(opt.only, id); };
    const bool tempOn = !opt.skipTemp && (opt.includeTemp || globalOn(L"temp"));
    const bool mruOn = globalOn(L"runmru");
    const bool clipOn = globalOn(L"clipboard");
    const bool binOn = globalOn(L"recyclebin");

    bool anyBrowserItem = false;
    for (auto& d : kItemDefs) if (!d.global && cfg.ItemChecked(d.id)) anyBrowserItem = true;

    std::vector<BrowserTarget> all = ResolveTargets(cfg);
    std::vector<BrowserTarget> sel;
    for (auto& t : all) {
        bool pick = opt.only.empty() ? t.enabled : InList(opt.only, t.id);
        bool present = false;
        for (auto& r : t.roots) if (IsDirW(r)) present = true;
        if (pick && present && anyBrowserItem) sel.push_back(t);
    }

    // progress: one unit per (browser, item) plus one per top-level entry of each temp path
    int total = 0, done = 0, lastPct = -1;
    for (size_t i = 0; i < sel.size(); i++)
        for (auto& d : kItemDefs)
            if (!d.global && cfg.ItemChecked(d.id)) total++;
    total += (int)mruOn + (int)clipOn + (int)binOn;
    if (tempOn)
        for (auto& raw : cfg.sysPaths) {
            std::wstring p = ExpandEnv(raw);
            if (!IsDangerousRoot(p) && IsDirW(p)) total += CountEntries(p);
        }
    if (total < 1) total = 1;
    auto report = [&]() {
        int pct = done >= total ? 100 : done * 100 / total;
        if (pct > lastPct) { lastPct = pct; if (progress) progress(pct); }
    };
    report();

    // 1. close running browsers
    if (!opt.noKill && !dry && cfg.killBrowsers) {
        for (auto& t : sel) {
            if (t.exe.empty() || !IsProcessRunning(t.exe)) continue;
            Say(c, tag + L"關閉 " + t.label + L" (" + t.exe + L")");
            CloseResult r = CloseProcessesByName(t.exe, cfg.gracefulTimeoutMs, cfg.forceTimeoutMs);
            if (r.failed > 0) { s.failed += (uint32_t)r.failed; Say(c, L"  [錯誤] 無法關閉 " + t.exe); }
            else Say(c, L"  已關閉 " + std::to_wstring(r.found) + L" 個程序 (正常 " + std::to_wstring(r.graceful) +
                        L"，強制 " + std::to_wstring(r.forced) + L")");
        }
    } else if (dry) {
        for (auto& t : sel)
            if (!t.exe.empty() && IsProcessRunning(t.exe)) Say(c, tag + t.label + L" 執行中，不會關閉");
    }

    if (!sel.empty() && cfg.ItemChecked(L"cookies")) {
        std::wstring bad;
        for (auto& d : cfg.cookieWhitelist)
            if (NormalizeDomain(d).empty()) bad += (bad.empty() ? L"" : L", ") + d;
        if (!bad.empty()) {
            s.failed++;
            s.note = L"未清除 Cookie，白名單有無法辨識的網域: " + bad;
            Say(c, L"  [錯誤] " + s.note);
        }
    }

    // 2. browser data
    for (auto& t : sel) {
        if (Cancelled(c)) break;
        std::vector<std::wstring> profiles = EnumProfiles(t);
        int kind = t.firefox ? F : C;
        auto runItem = [&](const wchar_t* itemId) {
            Summary before = s;
            for (auto& tg : kTargets) {
                if (wcscmp(tg.item, itemId) != 0 || !(tg.kind & kind)) continue;
                if (tg.scope == Scope::Root) {
                    for (auto& r : t.roots) if (IsDirW(r)) ApplyTarget(c, tg, r, t.firefox);
                } else {
                    for (auto& pr : profiles) ApplyTarget(c, tg, pr, t.firefox);
                }
                if (Cancelled(c)) return;
            }
            done++;
            report();
            if (s.bytes != before.bytes || s.files != before.files || s.dbOps != before.dbOps ||
                s.skipped != before.skipped || s.failed != before.failed) {
                std::wstring m = L"  " + tag + L"[" + t.label + L"] " + ItemLabel(itemId) + L": " +
                                 FormatBytes(s.bytes - before.bytes);
                if (s.files != before.files) m += L"，檔案 " + std::to_wstring(s.files - before.files);
                if (s.dbOps != before.dbOps) m += L"，資料庫/設定 " + std::to_wstring(s.dbOps - before.dbOps);
                if (s.skipped != before.skipped) m += L"，略過 " + std::to_wstring(s.skipped - before.skipped);
                if (s.failed != before.failed) m += L"，失敗 " + std::to_wstring(s.failed - before.failed);
                Say(c, m);
            }
        };
        for (auto& d : kItemDefs) {
            std::wstring id = d.id;
            if (d.global || id == L"compact" || !cfg.ItemChecked(id)) continue;
            runItem(d.id);
        }
        if (cfg.ItemChecked(L"compact") && !Cancelled(c)) runItem(L"compact");
    }

    // 3. Run dialog history (HKCU RunMRU)
    if (mruOn && !Cancelled(c)) {
        int failed = 0;
        int n = ClearRunMru(dry, &failed);
        s.dbOps += (uint32_t)n;
        s.failed += (uint32_t)failed;
        done++;
        report();
        if (n || failed) Say(c, L"  " + tag + L"[執行] 歷史記錄: " + std::to_wstring(n) + L" 筆" +
                                (failed ? L"，失敗 " + std::to_wstring(failed) : L""));
    }

    // 4. clipboard (current content only, not the Win+V history)
    if (clipOn && !Cancelled(c)) {
        if (ops.clipboardHasData()) {
            const DWORD e = dry ? 0 : ops.emptyClipboard();
            if (e == 0) {
                s.dbOps++;
                Say(c, L"  " + tag + L"[剪貼簿] " + (dry ? L"有內容，會清除" : L"已清除"));
            } else if (IsLockLike(e)) {
                s.skipped++;
                Say(c, L"  [略過] 剪貼簿使用中或無法存取");
            } else {
                s.failed++;
                Say(c, L"  [錯誤] 無法清除剪貼簿 (錯誤 " + std::to_wstring(e) + L")");
            }
        }
        done++;
        report();
    }

    // 5. Recycle Bin (all drives); an empty bin is never emptied
    if (binOn && !Cancelled(c)) {
        uint64_t n = 0, size = 0, left = 0, leftSize = 0;
        HRESULT hr = ops.queryBin(n, size);
        if (FAILED(hr)) n = size = 0;
        if (n > 0 && !dry) {
            hr = ops.emptyBin();
            // what is still there decides the result, whatever the call returned
            if (SUCCEEDED(ops.queryBin(left, leftSize))) {
                if (left == 0) hr = S_OK;
            } else if (FAILED(hr)) {
                left = n;
                leftSize = size;
            }
            n = n > left ? n - left : 0;
            size = size > leftSize ? size - leftSize : 0;
        }
        s.files += (uint32_t)n;
        s.bytes += size;
        if (FAILED(hr)) s.failed++;
        else s.skipped += (uint32_t)left;
        done++;
        report();
        if (n || left || FAILED(hr)) {
            std::wstring m = L"  " + tag + L"[資源回收筒] " + FormatBytes(size) + L"，項目 " + std::to_wstring(n);
            if (FAILED(hr)) {
                wchar_t code[32];
                swprintf(code, 32, L"，失敗 (0x%08lX)", (unsigned long)hr);
                m += code;
            } else if (left) {
                m += L"，略過 " + std::to_wstring(left);
            }
            Say(c, m);
        }
    }

    // 6. user temp
    if (tempOn && !Cancelled(c)) {
        uint64_t now;
        {
            FILETIME ft;
            GetSystemTimeAsFileTime(&ft);
            now = FtU64(ft);
        }
        uint64_t age = (uint64_t)cfg.minAgeHours * 3600ull * 10000000ull;
        c.filter = true;
        c.cutoff = now > age ? now - age : 0;
        c.excl = &cfg.excludes;
        c.unit = [&]() { done++; report(); };
        for (auto& raw : cfg.sysPaths) {
            std::wstring p = ExpandEnv(raw);
            if (IsDangerousRoot(p)) { Say(c, L"  [略過] 不安全的路徑: " + p); s.skipped++; continue; }
            if (!IsDirW(p)) continue;
            Summary before = s;
            DelTree(c, p, true);
            Say(c, L"  " + tag + L"[暫存] " + p + L": " + FormatBytes(s.bytes - before.bytes) + L"，檔案 " +
                       std::to_wstring(s.files - before.files));
        }
    }

    done = total;
    report();
    s.ms = (uint32_t)(GetTickCount64() - t0);
    return s;
}

std::wstring SummaryLine(const Summary& s, bool dry) {
    wchar_t buf[256];
    swprintf(buf, 256, L"%ls摘要: %ls %ls | 檔案 %u | 略過 %u | 失敗 %u | 資料庫/設定 %u | 耗時 %.2f s",
             dry ? L"[DRY-RUN] " : L"", dry ? L"可釋放" : L"已釋放", FormatBytes(s.bytes).c_str(), s.files,
             s.skipped, s.failed, s.dbOps, s.ms / 1000.0);
    return s.note.empty() ? std::wstring(buf) : buf + (L" | " + s.note);
}

std::wstring NowIso() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[32];
    swprintf(buf, 32, L"%04d-%02d-%02dT%02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

void WriteRunLog(const std::wstring& configPath, const std::wstring& line, int retentionDays) {
    size_t p = configPath.find_last_of(L'\\');
    std::wstring dir = (p == std::wstring::npos ? L"." : configPath.substr(0, p)) + L"\\logs";
    CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t name[64];
    swprintf(name, 64, L"cleaner_%04d%02d%02d.log", st.wYear, st.wMonth, st.wDay);
    std::wstring file = JoinPath(dir, name);
    std::string text = ToUtf8(NowIso() + L" " + line + L"\r\n");
    HANDLE h = CreateFileW(file.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD n;
        WriteFile(h, text.data(), (DWORD)text.size(), &n, nullptr);
        CloseHandle(h);
    }
    if (retentionDays <= 0) return;
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t now = FtU64(ft), age = (uint64_t)retentionDays * 86400ull * 10000000ull;
    uint64_t cutoff = now > age ? now - age : 0;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(JoinPath(dir, L"cleaner_*.log").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && FtU64(fd.ftLastWriteTime) < cutoff)
            DeleteFileW(JoinPath(dir, fd.cFileName).c_str());
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}
