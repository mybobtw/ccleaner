// main.cpp - entry point: argument parsing, CLI mode, GUI launch, single-instance guard.
// Exit codes: 0 ok, 1 partial failure, 2 another cleaning is running, 3 bad arguments / bad XML.
#include "cleaner.h"
#include "config_xml.h"
#include "gui.h"
#include "process.h"
#include "scheduler.h"
#include "util.h"
#include <windows.h>
#include <gdiplus.h>
#include <objbase.h>
#include <shellapi.h>
#include <cwchar>
#include <string>
#include <vector>

namespace {

constexpr int kExitOk = 0, kExitPartial = 1, kExitRunning = 2, kExitBadArgs = 3;

// ---------------------------------------------------------------- console output
HANDLE g_out = nullptr;
bool g_console = false;
bool g_attached = false;  // attached to the parent cmd/terminal window

void InitConsole() {
    g_attached = AttachConsole(ATTACH_PARENT_PROCESS) != FALSE;
    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!g_out || g_out == INVALID_HANDLE_VALUE) {
        g_out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (g_out == INVALID_HANDLE_VALUE) g_out = nullptr;
    }
    DWORD mode;
    g_console = g_out && GetConsoleMode(g_out, &mode);
    SetConsoleOutputCP(CP_UTF8);
}

// A GUI-subsystem exe does not make cmd wait, so the prompt is already printed when our output
// arrives. Feed one Enter to the parent console so it prints a fresh prompt below the output.
void FinishConsole() {
    if (!g_attached || !g_console) return;
    HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (in == INVALID_HANDLE_VALUE) return;
    INPUT_RECORD r[2] = {};
    for (int i = 0; i < 2; i++) {
        r[i].EventType = KEY_EVENT;
        r[i].Event.KeyEvent.bKeyDown = i == 0;
        r[i].Event.KeyEvent.wRepeatCount = 1;
        r[i].Event.KeyEvent.wVirtualKeyCode = VK_RETURN;
        r[i].Event.KeyEvent.wVirtualScanCode = (WORD)MapVirtualKeyW(VK_RETURN, MAPVK_VK_TO_VSC);
        r[i].Event.KeyEvent.uChar.UnicodeChar = L'\r';
    }
    DWORD n;
    WriteConsoleInputW(in, r, 2, &n);
    CloseHandle(in);
}

void Out(const std::wstring& s) {
    if (!g_out) return;
    std::wstring t = s + L"\r\n";
    DWORD n;
    if (g_console) WriteConsoleW(g_out, t.data(), (DWORD)t.size(), &n, nullptr);
    else {
        std::string u = ToUtf8(t);
        WriteFile(g_out, u.data(), (DWORD)u.size(), &n, nullptr);
    }
}

// Live progress bar on the current console line (only when stdout is a console, never when redirected).
bool g_barShown = false;
void WriteRaw(const std::wstring& s) {
    DWORD n;
    WriteConsoleW(g_out, s.data(), (DWORD)s.size(), &n, nullptr);
}
void ClearBar() {
    if (!g_console || !g_barShown) return;
    WriteRaw(L"\r" + std::wstring(48, L' ') + L"\r");
    g_barShown = false;
}
void DrawBar(int pct) {
    if (!g_console || !g_out) return;
    const int W = 30;
    int f = pct * W / 100;
    wchar_t tail[16];
    swprintf(tail, 16, L"] %3d%%", pct);
    WriteRaw(L"\r[" + std::wstring(f, L'#') + std::wstring(W - f, L'-') + tail);
    g_barShown = true;
}

// ---------------------------------------------------------------- args
struct Args {
    bool run = false, list = false, help = false, noKill = false, dry = false;
    bool incTemp = false, skipTemp = false, quiet = false, tray = false;
    std::wstring config;
    int tempDays = -1;  // --temp-days N (0 = all), -1 = use config
    std::vector<std::wstring> browsers;
    std::wstring bad;
};

void SplitComma(const std::wstring& v, std::vector<std::wstring>& out) {
    size_t pos = 0;
    while (pos <= v.size()) {
        size_t e = v.find(L',', pos);
        if (e == std::wstring::npos) e = v.size();
        std::wstring t = ToLowerW(v.substr(pos, e - pos));
        if (!t.empty()) out.push_back(t);
        pos = e + 1;
    }
}

Args Parse(int argc, wchar_t** argv) {
    Args a;
    for (int i = 1; i < argc && a.bad.empty(); i++) {
        std::wstring s = argv[i];
        auto value = [&](const wchar_t* name, std::wstring& dst) -> bool {
            std::wstring eq = std::wstring(name) + L"=";
            if (s == name) {
                if (i + 1 >= argc) { a.bad = std::wstring(name) + L" 需要參數值"; return true; }
                dst = argv[++i];
                return true;
            }
            if (s.compare(0, eq.size(), eq) == 0) { dst = s.substr(eq.size()); return true; }
            return false;
        };
        std::wstring v;
        if (s == L"--run") a.run = true;
        else if (s == L"--list") a.list = true;
        else if (s == L"--help" || s == L"-h" || s == L"/?") a.help = true;
        else if (s == L"--no-kill") a.noKill = true;
        else if (s == L"--dry-run") a.dry = true;
        else if (s == L"--include-temp") a.incTemp = true;
        else if (s == L"--skip-temp") a.skipTemp = true;
        else if (s == L"--quiet") a.quiet = true;
        else if (s == L"--tray") a.tray = true;
        else if (value(L"--config", v)) { if (a.bad.empty()) a.config = v; }
        else if (value(L"--temp-days", v)) {
            if (a.bad.empty()) {
                wchar_t* end = nullptr;
                long n = v.empty() ? -1 : wcstol(v.c_str(), &end, 10);
                if (v.empty() || *end != L'\0' || n < 0 || n > 365) a.bad = L"--temp-days 需為 0 到 365 的整數: " + v;
                else a.tempDays = (int)n;
            }
        }
        else if (value(L"--browser", v)) { if (a.bad.empty()) SplitComma(v, a.browsers); }
        else a.bad = L"未知參數: " + s;
    }
    if (a.bad.empty() && a.incTemp && a.skipTemp) a.bad = L"--include-temp 與 --skip-temp 不可同時使用";
    bool modifiers = a.noKill || a.dry || a.incTemp || a.skipTemp || a.quiet || a.tempDays >= 0 || !a.browsers.empty();
    if (a.bad.empty() && modifiers && !a.run && !a.list && !a.help) a.bad = L"該選項需搭配 --run";
    return a;
}

// Display width: CJK / full-width characters take two columns.
size_t DispWidth(const std::wstring& s) {
    size_t w = 0;
    for (wchar_t c : s) w += (c >= 0x1100 && (c <= 0x115F || (c >= 0x2E80 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) ||
                                              (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE6F) ||
                                              (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6))) ? 2 : 1;
    return w;
}

std::wstring Pad(const std::wstring& s, size_t w) {
    size_t d = DispWidth(s);
    return d >= w ? s : s + std::wstring(w - d, L' ');
}

void PrintHelp() {
    const size_t W = 22;
    auto row = [&](const wchar_t* opt, const wchar_t* desc) { Out(L"  " + Pad(opt, W) + desc); };
    Out(L"瀏覽器與系統暫存清理工具 (browser_cleaner.exe)");
    Out(L"");
    Out(L"用法: browser_cleaner.exe [選項]");
    Out(L"");
    row(L"(無參數)", L"啟動圖形介面");
    row(L"--run", L"依設定檔執行清理 (CLI)；已儲存「僅預覽」時只預覽");
    row(L"--list", L"列出目標瀏覽器與清理項目");
    row(L"--browser <id,...>", L"只處理指定目標 (edge,chrome,brave,opera,firefox,temp,runmru,自訂名稱)");
    row(L"--config <path>", L"指定設定檔 (.xml) 路徑");
    row(L"--no-kill", L"不關閉瀏覽器 (被鎖定的檔案會略過)");
    row(L"--dry-run", L"只統計，不刪除、不修改");
    row(L"--include-temp", L"強制清理使用者暫存檔 (%TEMP%)");
    row(L"--skip-temp", L"強制略過使用者暫存檔 (%TEMP%)");
    row(L"--temp-days <N>", L"只清除 N 天前的暫存檔 (0 = 全部；預設依設定檔)");
    row(L"--quiet", L"只輸出摘要行");
    row(L"--tray", L"GUI 啟動後直接縮到系統匣");
    row(L"--help", L"顯示本說明");
    Out(L"");
    Out(L"結束代碼:");
    row(L"0", L"成功");
    row(L"1", L"部分失敗");
    row(L"2", L"另一個清理正在進行");
    row(L"3", L"參數或 XML 異常");
}

void PrintList(const Config& cfg) {
    Out(Pad(L"ID", 12) + Pad(L"名稱", 12) + Pad(L"啟用", 8) + Pad(L"已安裝", 10) + L"程序");
    for (auto& t : ResolveTargets(cfg)) {
        bool present = false;
        for (auto& r : t.roots) if (IsDirW(r)) present = true;
        std::wstring state = !t.exe.empty() && IsProcessRunning(t.exe) ? L"執行中" : L"-";
        Out(Pad(t.id, 12) + Pad(t.label, 12) + Pad(t.enabled ? L"是" : L"否", 8) + Pad(present ? L"是" : L"否", 10) + state);
        if (present) for (auto& p : EnumProfiles(t)) Out(L"    " + p);
    }
    Out(Pad(L"runmru", 12) + Pad(L"「執行」歷史記錄", 12) + Pad(cfg.ItemChecked(L"runmru") ? L"是" : L"否", 8));
    Out(Pad(L"temp", 12) + Pad(L"使用者暫存檔", 12) + Pad(cfg.ItemChecked(L"temp") ? L"是" : L"否", 8));
    Out(L"");
    Out(Pad(L"項目 ID", 14) + Pad(L"預設勾選", 10) + L"目前");
    for (auto& d : kItemDefs)
        Out(Pad(d.id, 14) + Pad(d.defChecked ? L"是" : L"否", 10) + (cfg.ItemChecked(d.id) ? L"勾選" : L"未勾選") + L"  " + d.label);
}

int RunCli(const Args& a) {
    InitConsole();
    if (a.help) { PrintHelp(); return kExitOk; }
    if (!a.bad.empty()) {
        Out(L"錯誤: " + a.bad);
        Out(L"使用 --help 查看用法");
        return kExitBadArgs;
    }
    std::wstring path = a.config.empty() ? DefaultConfigPath() : a.config;
    Config cfg;
    std::wstring err;
    LoadResult lr = LoadConfig(path, cfg, err);
    if (lr == LoadResult::Invalid) {
        Out(L"錯誤: 設定檔異常 (" + path + L"): " + err);
        return kExitBadArgs;
    }
    if (lr == LoadResult::Missing && !a.quiet) Out(L"提示: 找不到設定檔，使用預設值 (" + path + L")");
    if (a.list) { PrintList(cfg); return kExitOk; }

    // validate --browser ids
    std::vector<BrowserTarget> targets = ResolveTargets(cfg);
    for (auto& id : a.browsers) {
        bool ok = id == L"temp" || id == L"runmru";
        for (auto& t : targets) if (t.id == id) ok = true;
        if (!ok) { Out(L"錯誤: 未知的目標 ID: " + id); return kExitBadArgs; }
    }

    Options o;
    o.dryRun = a.dry || cfg.dryRun; o.noKill = a.noKill; o.includeTemp = a.incTemp; o.skipTemp = a.skipTemp; o.only = a.browsers;
    if (cfg.dryRun && !a.dry && !a.quiet) Out(L"提示: 設定檔已啟用「僅預覽」，本次不會刪除");
    int pct = 0;
    LogFn log = [&](const std::wstring& m) {
        if (a.quiet) return;
        wchar_t pre[16];
        swprintf(pre, 16, L"[%3d%%] ", pct);
        ClearBar();
        Out(pre + m);
        DrawBar(pct);
    };
    ProgressFn prog = [&](int p) { pct = p; DrawBar(p); };
    int savedAge = cfg.minAgeHours;
    if (a.tempDays >= 0) cfg.minAgeHours = a.tempDays * 24;  // one-off override, never written back
    Summary s = RunClean(cfg, o, log, nullptr, prog);
    cfg.minAgeHours = savedAge;
    ClearBar();
    std::wstring line = SummaryLine(s, o.dryRun);
    Out(line);
    WriteRunLog(path, line, cfg.logRetentionDays);
    if (!o.dryRun && lr == LoadResult::Ok) AppendStat(path, cfg, {NowIso(), s.bytes}, err);
    return s.failed > 0 ? kExitPartial : kExitOk;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    Args a = Parse(argc, argv);
    LocalFree(argv);

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool cli = a.run || a.list || a.help || !a.bad.empty();

    HANDLE mtx = nullptr;
    if (a.run) {
        mtx = TryCleanLock();  // an idle GUI does not hold it
        if (!mtx) {
            InitConsole();
            Out(L"錯誤: 另一個清理正在進行");
            FinishConsole();
            CoUninitialize();
            return kExitRunning;
        }
    } else if (!cli) {
        mtx = CreateMutexW(nullptr, FALSE, L"Local\\BrowserCleaner_SingleInstance_Mutex");
        if (mtx && GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(mtx);
            WakeExistingWindow();
            CoUninitialize();
            return kExitOk;
        }
    }

    int rc;
    if (cli) {
        rc = RunCli(a);
        FinishConsole();
    } else {
        Gdiplus::GdiplusStartupInput in;
        ULONG_PTR token = 0;
        Gdiplus::GdiplusStartup(&token, &in, nullptr);
        rc = RunGui(hInst, a.config.empty() ? DefaultConfigPath() : a.config, a.tray);
        Gdiplus::GdiplusShutdown(token);
    }
    if (mtx) CloseHandle(mtx);
    CoUninitialize();
    return rc;
}
