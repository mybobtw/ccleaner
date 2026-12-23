#include "config_xml.h"
#include "util.h"
#include <comdef.h>
#include <cwchar>
#include <cstdlib>
#import <msxml6.dll> rename_namespace("Msx")


const ItemDef kItemDefs[kItemCount] = {
    {L"metered",      L"計量暫存檔案",         true},
    {L"history",      L"網際網路歷程記錄",     true},
    {L"cache",        L"網際網路快取",         true},
    {L"session",      L"工作階段",             true},
    {L"siteprefs",    L"網站偏好設定",         true},
    {L"crash",        L"當機報告",             true},
    {L"geoloc",       L"即時定位",             true},
    {L"downloads",    L"下載歷程記錄",         true},
    {L"lastdl",       L"最後下載位置",         true},
    {L"compact",      L"精簡資料庫",           true},
    {L"temp",         L"使用者暫存檔(%TEMP%)", true,  true},
    {L"runmru",       L"「執行」歷史記錄",     true,  true},
    {L"passwords",    L"儲存的密碼",           false},
    {L"forms",        L"儲存的表單資訊",       false},
    {L"bookmarkbak",  L"書籤備份",             false},
    {L"cookies",      L"Cookie",               false},
    {L"clipboard",    L"剪貼簿",               true,  true},
    {L"recyclebin",   L"資源回收筒",           true,  true},
};

bool IsGlobalItem(const std::wstring& id) {
    for (auto& d : kItemDefs) if (id == d.id) return d.global;
    return false;
}

const BrowserDef kBrowserDefs[kBrowserCount] = {
    {L"edge",    L"Edge",    L"msedge.exe",  false, L"%LOCALAPPDATA%\\Microsoft\\Edge\\User Data", nullptr},
    {L"chrome",  L"Chrome",  L"chrome.exe",  false, L"%LOCALAPPDATA%\\Google\\Chrome\\User Data", nullptr},
    {L"brave",   L"Brave",   L"brave.exe",   false, L"%LOCALAPPDATA%\\BraveSoftware\\Brave-Browser\\User Data", nullptr},
    {L"opera",   L"Opera",   L"opera.exe",   false, L"%APPDATA%\\Opera Software\\Opera Stable", L"%LOCALAPPDATA%\\Opera Software\\Opera Stable"},
    {L"firefox", L"Firefox", L"firefox.exe", true,  L"%APPDATA%\\Mozilla\\Firefox", L"%LOCALAPPDATA%\\Mozilla\\Firefox"},
};

bool Config::ItemChecked(const std::wstring& id) const {
    for (auto& i : items) if (i.id == id) return i.checked;
    return false;
}
void Config::SetItem(const std::wstring& id, bool v) {
    for (auto& i : items) if (i.id == id) { i.checked = v; return; }
    items.push_back({id, v});
}
bool Config::BrowserEnabled(const std::wstring& id) const {
    for (auto& b : browsers) if (b.id == id) return b.enabled;
    return false;
}
void Config::SetBrowser(const std::wstring& id, bool v) {
    for (auto& b : browsers) if (b.id == id) { b.enabled = v; return; }
    browsers.push_back({id, v});
}

Config DefaultConfig() {
    Config c;
    for (auto& d : kItemDefs) c.items.push_back({d.id, d.defChecked});
    for (auto& b : kBrowserDefs) c.browsers.push_back({b.id, true});
    c.sysPaths.push_back(L"%TEMP%");
    return c;
}

namespace {

std::wstring Trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) a++;
    while (b > a && iswspace(s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::wstring NodeText(const Msx::IXMLDOMNodePtr& n) {
    if (!n) return L"";
    _bstr_t t = n->text;
    const wchar_t* p = (const wchar_t*)t;
    return Trim(p ? p : L"");
}

bool HasAttr(const Msx::IXMLDOMElementPtr& e, const wchar_t* name, std::wstring& out) {
    _variant_t v = e->getAttribute(name);
    if (v.vt == VT_NULL || v.vt == VT_EMPTY) return false;
    _bstr_t b(v);
    const wchar_t* p = (const wchar_t*)b;
    out = Trim(p ? p : L"");
    return true;
}

bool ParseBool(const std::wstring& s, bool& out) {
    if (s == L"true" || s == L"1") { out = true; return true; }
    if (s == L"false" || s == L"0") { out = false; return true; }
    return false;
}

bool ParseInt(const std::wstring& s, int lo, int hi, int& out) {
    if (s.empty()) return false;
    wchar_t* e = nullptr;
    long v = wcstol(s.c_str(), &e, 10);
    if (*e != 0) return false;
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    out = (int)v;
    return true;
}

bool ParseTime(const std::wstring& s, int& h, int& m) {
    if (s.size() != 5 || s[2] != L':') return false;
    if (!iswdigit(s[0]) || !iswdigit(s[1]) || !iswdigit(s[3]) || !iswdigit(s[4])) return false;
    h = (s[0] - L'0') * 10 + (s[1] - L'0');
    m = (s[3] - L'0') * 10 + (s[4] - L'0');
    return h <= 23 && m <= 59;
}

bool ValidDays(const std::wstring& s) {
    static const wchar_t* ok[] = {L"MON", L"TUE", L"WED", L"THU", L"FRI", L"SAT", L"SUN"};
    if (s.empty()) return false;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t e = s.find(L',', pos);
        if (e == std::wstring::npos) e = s.size();
        std::wstring tok = s.substr(pos, e - pos);
        bool found = false;
        for (auto o : ok) if (tok == o) found = true;
        if (!found) return false;
        pos = e + 1;
    }
    return true;
}

bool Parse(const Msx::IXMLDOMElementPtr& root, Config& c, std::wstring& err) {
    auto geti = [&](const wchar_t* xp, int lo, int hi, int& dst) -> bool {
        Msx::IXMLDOMNodePtr n = root->selectSingleNode(xp);
        if (!n) return true;
        if (!ParseInt(NodeText(n), lo, hi, dst)) { err = std::wstring(xp) + L" 值無效"; return false; }
        return true;
    };
    auto getb = [&](const wchar_t* xp, bool& dst) -> bool {
        Msx::IXMLDOMNodePtr n = root->selectSingleNode(xp);
        if (!n) return true;
        if (!ParseBool(NodeText(n), dst)) { err = std::wstring(xp) + L" 值無效"; return false; }
        return true;
    };
    if (!geti(L"General/GracefulTimeoutMs", 0, 600000, c.gracefulTimeoutMs)) return false;
    if (!geti(L"General/ForceTimeoutMs", 0, 600000, c.forceTimeoutMs)) return false;
    if (!geti(L"General/LogRetentionDays", 0, 3650, c.logRetentionDays)) return false;
    if (!getb(L"General/Autostart", c.autostart)) return false;
    if (!getb(L"General/KillBrowsers", c.killBrowsers)) return false;
    if (!getb(L"General/DryRun", c.dryRun)) return false;
    if (!geti(L"General/ChartPoints", 7, 14, c.chartPoints)) return false;
    c.chartPoints = c.chartPoints <= 10 ? 7 : 14;

    Msx::IXMLDOMNodePtr sn = root->selectSingleNode(L"Schedule");
    if (sn) {
        Msx::IXMLDOMElementPtr se = sn;
        std::wstring v;
        if (HasAttr(se, L"enabled", v) && !ParseBool(v, c.schedEnabled)) { err = L"Schedule/@enabled 值無效"; return false; }
        if (HasAttr(se, L"type", v)) {
            if (v != L"daily" && v != L"weekly") { err = L"Schedule/@type 值無效"; return false; }
            c.schedType = v;
        }
        if (HasAttr(se, L"time", v) && !ParseTime(v, c.schedHour, c.schedMin)) { err = L"Schedule/@time 值無效"; return false; }
        if (HasAttr(se, L"days", v)) {
            if (!ValidDays(v)) { err = L"Schedule/@days 值無效"; return false; }
            c.schedDays = v;
        }
    }

    Msx::IXMLDOMNodeListPtr bl = root->selectNodes(L"Browsers/Browser");
    for (long i = 0; bl && i < bl->length; i++) {
        Msx::IXMLDOMElementPtr e = bl->item[i];
        std::wstring id, en;
        if (!HasAttr(e, L"id", id)) continue;
        bool v = true;
        if (HasAttr(e, L"enabled", en) && !ParseBool(en, v)) { err = L"Browser/@enabled 值無效"; return false; }
        for (auto& b : c.browsers) if (b.id == id) b.enabled = v;
    }

    Msx::IXMLDOMNodeListPtr cl = root->selectNodes(L"CustomPaths/Path");
    for (long i = 0; cl && i < cl->length; i++) {
        Msx::IXMLDOMElementPtr e = cl->item[i];
        CustomPath cp;
        std::wstring v;
        cp.path = NodeText(e);
        if (cp.path.empty()) continue;
        HasAttr(e, L"name", cp.name);
        if (cp.name.empty()) cp.name = L"custom" + std::to_wstring(i + 1);
        cp.type = L"chromium";
        if (HasAttr(e, L"type", v)) {
            if (v != L"chromium" && v != L"firefox") { err = L"CustomPaths/Path/@type 值無效"; return false; }
            cp.type = v;
        }
        HasAttr(e, L"exe", cp.exe);
        if (HasAttr(e, L"enabled", v) && !ParseBool(v, cp.enabled)) { err = L"CustomPaths/Path/@enabled 值無效"; return false; }
        c.customs.push_back(cp);
    }

    Msx::IXMLDOMNodeListPtr wl = root->selectNodes(L"CookieWhitelist/Domain");
    for (long i = 0; wl && i < wl->length; i++) {
        std::wstring d = NodeText(wl->item[i]);
        if (!d.empty()) c.cookieWhitelist.push_back(d);
    }

    Msx::IXMLDOMNodePtr sp = root->selectSingleNode(L"SystemPaths");
    if (sp) {
        Msx::IXMLDOMElementPtr se = sp;
        std::wstring v;
        if (HasAttr(se, L"minAgeHours", v) && !ParseInt(v, 0, 8760, c.minAgeHours)) { err = L"SystemPaths/@minAgeHours 值無效"; return false; }
        Msx::IXMLDOMNodeListPtr pl = sp->selectNodes(L"Path");
        std::vector<std::wstring> paths;
        for (long i = 0; pl && i < pl->length; i++) {
            std::wstring p = NodeText(pl->item[i]);
            if (!p.empty()) paths.push_back(p);
        }
        if (!paths.empty()) c.sysPaths = paths;
        Msx::IXMLDOMNodeListPtr el = sp->selectNodes(L"Exclude");
        for (long i = 0; el && i < el->length; i++) {
            std::wstring p = NodeText(el->item[i]);
            if (!p.empty()) c.excludes.push_back(p);
        }
    }

    Msx::IXMLDOMNodeListPtr il = root->selectNodes(L"Items/Item");
    for (long i = 0; il && i < il->length; i++) {
        Msx::IXMLDOMElementPtr e = il->item[i];
        std::wstring id, ck;
        if (!HasAttr(e, L"id", id)) continue;
        bool v = false;
        if (!HasAttr(e, L"checked", ck) || !ParseBool(ck, v)) { err = L"Item/@checked 值無效: " + id; return false; }
        for (auto& it : c.items) if (it.id == id) it.checked = v;
    }

    Msx::IXMLDOMNodeListPtr rl = root->selectNodes(L"RecentStats/Run");
    for (long i = 0; rl && i < rl->length; i++) {
        Msx::IXMLDOMElementPtr e = rl->item[i];
        std::wstring t, b;
        if (!HasAttr(e, L"time", t) || !HasAttr(e, L"bytes", b)) continue;
        wchar_t* endp = nullptr;
        unsigned long long v = _wcstoui64(b.c_str(), &endp, 10);
        if (b.empty() || *endp != 0) { err = L"Run/@bytes 值無效"; return false; }
        c.stats.push_back({t, v});
    }
    if (c.stats.size() > 30) c.stats.erase(c.stats.begin(), c.stats.end() - 30);
    return true;
}

struct Writer {
    Msx::IXMLDOMDocument2Ptr doc;
    static std::wstring Indent(int depth) { return L"\n" + std::wstring((size_t)depth * 2, L' '); }
    Msx::IXMLDOMElementPtr Add(const Msx::IXMLDOMElementPtr& parent, const wchar_t* name, int depth, const wchar_t* text = nullptr) {
        parent->appendChild(doc->createTextNode(_bstr_t(Indent(depth).c_str())));
        Msx::IXMLDOMElementPtr e = doc->createElement(name);
        if (text) e->text = _bstr_t(text);
        parent->appendChild(e);
        return e;
    }
    void Close(const Msx::IXMLDOMElementPtr& parent, int depth) {
        parent->appendChild(doc->createTextNode(_bstr_t(Indent(depth).c_str())));
    }
    void Attr(const Msx::IXMLDOMElementPtr& e, const wchar_t* n, const std::wstring& v) {
        e->setAttribute(n, _variant_t(v.c_str()));
    }
};

const wchar_t* B(bool v) { return v ? L"true" : L"false"; }

// Serialises config file access between processes. Recursive on one thread, so nested use is fine.
struct ConfigLock {
    HANDLE h = CreateMutexW(nullptr, FALSE, L"Local\\BrowserCleaner_Config_Mutex");
    ConfigLock() { if (h) WaitForSingleObject(h, 5000); }
    ~ConfigLock() { if (h) { ReleaseMutex(h); CloseHandle(h); } }
};

}  // namespace

LoadResult LoadConfig(const std::wstring& path, Config& cfg, std::wstring& err) {
    ConfigLock lock;
    cfg = DefaultConfig();
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        err = L"找不到設定檔";
        return LoadResult::Missing;
    }
    try {
        Msx::IXMLDOMDocument2Ptr doc;
        if (FAILED(doc.CreateInstance(__uuidof(Msx::DOMDocument60)))) { err = L"無法建立 MSXML6"; return LoadResult::Invalid; }
        doc->async = VARIANT_FALSE;
        doc->validateOnParse = VARIANT_FALSE;
        doc->resolveExternals = VARIANT_FALSE;
        doc->setProperty(L"ProhibitDTD", _variant_t(true));
        if (doc->load(_variant_t(path.c_str())) != VARIANT_TRUE) {
            _bstr_t r = doc->parseError->reason;
            const wchar_t* p = (const wchar_t*)r;
            err = std::wstring(L"XML 解析失敗: ") + (p ? Trim(p) : L"");
            cfg = DefaultConfig();
            return LoadResult::Invalid;
        }
        Msx::IXMLDOMElementPtr root = doc->documentElement;
        if (!root || std::wstring((const wchar_t*)root->nodeName) != L"BrowserCleaner") {
            err = L"根節點必須是 BrowserCleaner";
            return LoadResult::Invalid;
        }
        if (!Parse(root, cfg, err)) { cfg = DefaultConfig(); return LoadResult::Invalid; }
        return LoadResult::Ok;
    } catch (const _com_error& e) {
        err = std::wstring(L"XML 例外: ") + e.ErrorMessage();
        cfg = DefaultConfig();
        return LoadResult::Invalid;
    }
}

bool SaveConfig(const std::wstring& path, const Config& c, std::wstring& err) {
    ConfigLock lock;
    try {
        Writer w;
        if (FAILED(w.doc.CreateInstance(__uuidof(Msx::DOMDocument60)))) { err = L"無法建立 MSXML6"; return false; }
        w.doc->appendChild(w.doc->createProcessingInstruction(L"xml", L"version=\"1.0\" encoding=\"UTF-8\""));
        Msx::IXMLDOMElementPtr root = w.doc->createElement(L"BrowserCleaner");
        w.Attr(root, L"version", L"1");
        w.doc->appendChild(root);

        Msx::IXMLDOMElementPtr g = w.Add(root, L"General", 1);
        w.Add(g, L"GracefulTimeoutMs", 2, std::to_wstring(c.gracefulTimeoutMs).c_str());
        w.Add(g, L"ForceTimeoutMs", 2, std::to_wstring(c.forceTimeoutMs).c_str());
        w.Add(g, L"LogRetentionDays", 2, std::to_wstring(c.logRetentionDays).c_str());
        w.Add(g, L"Autostart", 2, B(c.autostart));
        w.Add(g, L"KillBrowsers", 2, B(c.killBrowsers));
        w.Add(g, L"DryRun", 2, B(c.dryRun));
        w.Add(g, L"ChartPoints", 2, std::to_wstring(c.chartPoints).c_str());
        w.Close(g, 1);

        Msx::IXMLDOMElementPtr s = w.Add(root, L"Schedule", 1);
        wchar_t tm[8];
        swprintf(tm, 8, L"%02d:%02d", c.schedHour, c.schedMin);
        w.Attr(s, L"enabled", B(c.schedEnabled));
        w.Attr(s, L"type", c.schedType);
        w.Attr(s, L"time", tm);
        w.Attr(s, L"days", c.schedDays);

        Msx::IXMLDOMElementPtr bs = w.Add(root, L"Browsers", 1);
        for (auto& b : c.browsers) {
            Msx::IXMLDOMElementPtr e = w.Add(bs, L"Browser", 2);
            w.Attr(e, L"id", b.id);
            w.Attr(e, L"enabled", B(b.enabled));
        }
        w.Close(bs, 1);

        Msx::IXMLDOMElementPtr cs = w.Add(root, L"CustomPaths", 1);
        for (auto& cp : c.customs) {
            Msx::IXMLDOMElementPtr e = w.Add(cs, L"Path", 2, cp.path.c_str());
            w.Attr(e, L"name", cp.name);
            w.Attr(e, L"type", cp.type);
            w.Attr(e, L"exe", cp.exe);
            w.Attr(e, L"enabled", B(cp.enabled));
        }
        w.Close(cs, 1);

        Msx::IXMLDOMElementPtr cw = w.Add(root, L"CookieWhitelist", 1);
        for (auto& d : c.cookieWhitelist) w.Add(cw, L"Domain", 2, d.c_str());
        w.Close(cw, 1);

        Msx::IXMLDOMElementPtr sp = w.Add(root, L"SystemPaths", 1);
        w.Attr(sp, L"minAgeHours", std::to_wstring(c.minAgeHours));
        for (auto& p : c.sysPaths) w.Add(sp, L"Path", 2, p.c_str());
        for (auto& p : c.excludes) w.Add(sp, L"Exclude", 2, p.c_str());
        w.Close(sp, 1);

        Msx::IXMLDOMElementPtr is = w.Add(root, L"Items", 1);
        for (auto& i : c.items) {
            Msx::IXMLDOMElementPtr e = w.Add(is, L"Item", 2);
            w.Attr(e, L"id", i.id);
            w.Attr(e, L"checked", B(i.checked));
        }
        w.Close(is, 1);

        Msx::IXMLDOMElementPtr rs = w.Add(root, L"RecentStats", 1);
        size_t from = c.stats.size() > 30 ? c.stats.size() - 30 : 0;
        for (size_t i = from; i < c.stats.size(); i++) {
            Msx::IXMLDOMElementPtr e = w.Add(rs, L"Run", 2);
            w.Attr(e, L"time", c.stats[i].time);
            w.Attr(e, L"bytes", std::to_wstring(c.stats[i].bytes));
        }
        w.Close(rs, 1);
        w.Close(root, 0);

        std::wstring tmp = path + L".tmp";
        w.doc->save(_variant_t(tmp.c_str()));
        if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            err = L"無法寫入設定檔 (錯誤 " + std::to_wstring(GetLastError()) + L")";
            DeleteFileW(tmp.c_str());
            return false;
        }
        return true;
    } catch (const _com_error& e) {
        err = std::wstring(L"XML 例外: ") + e.ErrorMessage();
        return false;
    }
}

bool AppendStat(const std::wstring& path, Config& cfg, const StatRec& rec, std::wstring& err) {
  ConfigLock lock;
  Config disk;
  std::wstring e;
  if (LoadConfig(path, disk, e) != LoadResult::Ok) disk = cfg;
  disk.stats.push_back(rec);
  if (disk.stats.size() > 30) disk.stats.erase(disk.stats.begin(), disk.stats.end() - 30);
  cfg.stats = disk.stats;
  return SaveConfig(path, disk, err);
}

bool SaveSettings(const std::wstring& path, Config& cfg, std::wstring& err) {
  ConfigLock lock;
  Config disk;
  std::wstring e;
  if (LoadConfig(path, disk, e) == LoadResult::Ok) cfg.stats = disk.stats;
  return SaveConfig(path, cfg, err);
}

std::wstring DefaultConfigPath() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    std::wstring exe(buf, n);
    size_t dot = exe.find_last_of(L'.');
    size_t sep = exe.find_last_of(L'\\');
    if (dot == std::wstring::npos || (sep != std::wstring::npos && dot < sep)) return exe + L".xml";
    return exe.substr(0, dot) + L".xml";  // same folder, same base name as the exe
}

int StepAgeDays(int days, int dir) {
    static const int kSteps[] = {0, 1, 3, 7, 14, 30, 60, 90, 180, 365};
    const int n = (int)(sizeof(kSteps) / sizeof(kSteps[0]));
    if (dir > 0) {
        for (int i = 0; i < n; i++) if (kSteps[i] > days) return kSteps[i];
        return kSteps[n - 1];
    }
    for (int i = n - 1; i >= 0; i--) if (kSteps[i] < days) return kSteps[i];
    return 0;
}
