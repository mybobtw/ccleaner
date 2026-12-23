#include "gui.h"
#include "cleaner.h"
#include "config_xml.h"
#include "scheduler.h"
#include "tray.h"
#include "util.h"
#include "ui_theme.h"
#include <windowsx.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

const wchar_t* kGuiClass = L"BrowserCleanerWnd";

UINT ShowMeMessage() {
    static UINT m = RegisterWindowMessageW(L"BrowserCleaner_ShowMe");
    return m;
}

bool WakeExistingWindow() {
    HWND h = FindWindowW(kGuiClass, nullptr);
    if (!h) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    AllowSetForegroundWindow(pid);
    PostMessageW(h, ShowMeMessage(), 0, 0);
    return true;
}

namespace {

namespace G = Gdiplus;

constexpr UINT WM_APP_DONE = WM_APP + 2;
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMs = 60;  // throttle: at most ~16 redraws per second

enum WId {
    W_ITEM0 = 100,      // 18 items
    W_BROWSER0 = 200,   // 5 browsers
    W_SCHED_EN = 300, W_SCHED_TYPE, W_TIMELBL, W_HOUR_DN, W_HOURTXT, W_HOUR_UP, W_COLON, W_MIN_DN, W_MINTXT, W_MIN_UP,
    W_DAY0 = 320,       // 7 weekdays
    W_AUTOSTART = 340, W_DRYRUN,
    W_ALL = 350, W_NONE, W_DEFAULT,
    W_CLEAN = 360, W_SAVE,
    W_RANGE = 370,
    W_MINI = 380, W_CLOSE,
    W_AGELBL = 390, W_AGE_DN, W_AGETXT, W_AGE_UP,
};

enum class WT { Check, Button, Chip, TitleBtn, Label };

struct Widget {
    int id;
    WT type;
    G::RectF r;  // logical px, relative to card origin
    std::wstring text;
    bool checked = false;
    bool enabled = true;
    int role = 1;  // Button: 0 primary(amber) 1 secondary(blue) 2 ghost
};

const wchar_t* kDayCodes[7] = {L"MON", L"TUE", L"WED", L"THU", L"FRI", L"SAT", L"SUN"};
const wchar_t* kDayNames[7] = {L"一", L"二", L"三", L"四", L"五", L"六", L"日"};

struct App {
    HWND hwnd = nullptr;
    std::wstring cfgPath;
    Config cfg;    // working copy edited by the widgets (not in effect until saved)
    Config saved;  // last saved settings: what 立即清理, the tray and the schedule actually use
    bool unsaved = false;
    float s = 1.0f;
    int pw = 0, ph = 0;
    std::vector<Widget> ws;
    int hover = -1, press = -1, focus = -1;
    std::unique_ptr<G::FontFamily> famUi, famMono;
    std::unique_ptr<G::Font> fUi, fUiB, fMono, fBig;
    std::unique_ptr<G::Bitmap> base, frame;  // cache layers
    HBITMAP dib = nullptr;                   // output layer
    HGDIOBJ oldBmp = nullptr;
    void* bits = nullptr;
    HDC mem = nullptr;
    std::atomic<bool> dirty{true};
    bool baseDirty = true, tracking = false;
    bool dryRun = false, settingsDirty = false;
    int chartN = 14;
    // clean state
    std::thread worker;
    std::atomic<bool> busy{false}, cancel{false};
    std::atomic<int> pct{0};
    std::mutex mu;
    std::wstring status = L"就緒";
    Summary last;
    bool haveLast = false, lastDry = false;
    Tray tray;
    HICON icon = nullptr, iconBig = nullptr;
    std::unique_ptr<G::Bitmap> logo;
    UINT msgTaskbar = 0;
    bool installed[kBrowserCount] = {};
};

App app;

// ------------------------------------------------------------ helpers

G::RectF S(const G::RectF& r) {
    const float k = app.s, gl = (float)theme::kGlow;
    return G::RectF((r.X + gl) * k, (r.Y + gl) * k, r.Width * k, r.Height * k);
}

G::RectF Lr(float x, float y, float w, float h) { return G::RectF(x, y, w, h); }

void RoundPath(G::GraphicsPath& p, const G::RectF& r, float rad) {
    float d = rad * 2;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}

void Txt(G::Graphics& g, const std::wstring& t, const G::Font& f, const G::Color& c, const G::RectF& r,
         G::StringAlignment h = G::StringAlignmentNear, G::StringAlignment v = G::StringAlignmentCenter,
         bool ellipsis = false) {
    G::StringFormat sf(G::StringFormat::GenericTypographic());
    sf.SetAlignment(h);
    sf.SetLineAlignment(v);
    sf.SetFormatFlags(G::StringFormatFlagsNoWrap);
    sf.SetTrimming(ellipsis ? G::StringTrimmingEllipsisCharacter : G::StringTrimmingNone);
    G::SolidBrush b(c);
    g.DrawString(t.c_str(), -1, &f, r, &sf, &b);
}

Widget* W(int id) {
    for (auto& w : app.ws) if (w.id == id) return &w;
    return nullptr;
}

std::wstring Trim(std::wstring s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == L' ' || s[a] == L'\t')) a++;
    return s.substr(a);
}

void SetStatus(const std::wstring& m) {
    std::lock_guard<std::mutex> lk(app.mu);
    app.status = Trim(m);
    app.dirty = true;
}

std::wstring GetStatus() {
    std::lock_guard<std::mutex> lk(app.mu);
    return app.status;
}

bool DayOn(const std::wstring& days, const wchar_t* code) {
    size_t pos = 0;
    while (pos <= days.size()) {
        size_t e = days.find(L',', pos);
        if (e == std::wstring::npos) e = days.size();
        if (days.substr(pos, e - pos) == code) return true;
        pos = e + 1;
    }
    return false;
}

// ------------------------------------------------------------ widgets

void AddW(int id, WT t, const G::RectF& r, const std::wstring& text, int role = 1) {
    Widget w;
    w.id = id; w.type = t; w.r = r; w.text = text; w.role = role;
    app.ws.push_back(w);
}

void BuildWidgets() {
    app.ws.clear();
    AddW(W_MINI, WT::TitleBtn, Lr(696, 8, 32, 32), L"");
    AddW(W_CLOSE, WT::TitleBtn, Lr(736, 8, 32, 32), L"");
    const int perCol = (kItemCount + 1) / 2;
    for (int i = 0; i < kItemCount; i++) {
        int col = i / perCol, row = i % perCol;
        AddW(W_ITEM0 + i, WT::Check, Lr(20.f + col * 200, 84.f + row * 26, 196, 26), kItemDefs[i].label);
    }
    AddW(W_AGELBL, WT::Label, Lr(224, 320, 76, 28), L"暫存檔天數");
    AddW(W_AGE_DN, WT::Button, Lr(302, 320, 24, 28), L"-", 2);
    AddW(W_AGETXT, WT::Label, Lr(330, 320, 52, 28), L"全部");
    AddW(W_AGE_UP, WT::Button, Lr(384, 320, 24, 28), L"+", 2);
    AddW(W_ALL, WT::Button, Lr(20, 354, 92, 30), L"全選", 2);
    AddW(W_NONE, WT::Button, Lr(120, 354, 92, 30), L"全不選", 2);
    AddW(W_DEFAULT, WT::Button, Lr(220, 354, 92, 30), L"預設值", 2);
    for (int i = 0; i < kBrowserCount; i++)
        AddW(W_BROWSER0 + i, WT::Check, Lr(440, 84.f + i * 28, 150, 28), kBrowserDefs[i].label);
    AddW(W_SCHED_EN, WT::Check, Lr(440, 262, 110, 28), L"啟用排程");
    AddW(W_SCHED_TYPE, WT::Chip, Lr(560, 262, 70, 28), L"每日");
    AddW(W_TIMELBL, WT::Label, Lr(440, 292, 44, 28), L"時間");
    AddW(W_HOUR_DN, WT::Button, Lr(490, 292, 24, 28), L"-", 2);
    AddW(W_HOURTXT, WT::Label, Lr(516, 292, 30, 28), L"03");
    AddW(W_HOUR_UP, WT::Button, Lr(548, 292, 24, 28), L"+", 2);
    AddW(W_COLON, WT::Label, Lr(574, 292, 10, 28), L":");
    AddW(W_MIN_DN, WT::Button, Lr(588, 292, 24, 28), L"-", 2);
    AddW(W_MINTXT, WT::Label, Lr(614, 292, 30, 28), L"00");
    AddW(W_MIN_UP, WT::Button, Lr(646, 292, 24, 28), L"+", 2);
    for (int i = 0; i < 7; i++) AddW(W_DAY0 + i, WT::Chip, Lr(440.f + i * 44, 322, 40, 28), kDayNames[i]);
    AddW(W_AUTOSTART, WT::Check, Lr(440, 356, 140, 28), L"開機自動啟動");
    AddW(W_DRYRUN, WT::Check, Lr(590, 356, 170, 28), L"僅預覽 (dry-run)");
    AddW(W_RANGE, WT::Chip, Lr(664, 398, 88, 24), L"近 14 次");
    AddW(W_CLEAN, WT::Button, Lr(20, 574, 150, 40), L"立即清理", 0);
    AddW(W_SAVE, WT::Button, Lr(182, 574, 120, 40), L"儲存設定", 1);
}

void Sync() {
    for (int i = 0; i < kItemCount; i++) W(W_ITEM0 + i)->checked = app.cfg.ItemChecked(kItemDefs[i].id);
    for (int i = 0; i < kBrowserCount; i++) {
        Widget* b = W(W_BROWSER0 + i);
        b->enabled = app.installed[i];  // not installed => greyed out, cannot be ticked
        b->checked = app.installed[i] && app.cfg.BrowserEnabled(kBrowserDefs[i].id);
        b->text = std::wstring(kBrowserDefs[i].label) + (app.installed[i] ? L"" : L" (未安裝)");
    }
    bool weekly = app.cfg.schedType == L"weekly";
    W(W_SCHED_EN)->checked = app.cfg.schedEnabled;
    W(W_SCHED_TYPE)->text = weekly ? L"每週" : L"每日";
    for (int i = 0; i < 7; i++) {
        Widget* d = W(W_DAY0 + i);
        d->checked = DayOn(app.cfg.schedDays, kDayCodes[i]);
        d->enabled = weekly;
    }
    wchar_t b[8];
    swprintf(b, 8, L"%02d", app.cfg.schedHour);
    W(W_HOURTXT)->text = b;
    swprintf(b, 8, L"%02d", app.cfg.schedMin);
    W(W_MINTXT)->text = b;
    {
        int days = (app.cfg.minAgeHours + 23) / 24;
        W(W_AGETXT)->text = days == 0 ? std::wstring(L"全部") : std::to_wstring(days) + L" 天";
        bool on = app.cfg.ItemChecked(L"temp");  // only meaningful when temp cleaning is ticked
        W(W_AGE_DN)->enabled = W(W_AGE_UP)->enabled = on;
    }
    W(W_AUTOSTART)->checked = app.cfg.autostart;
    W(W_DRYRUN)->checked = app.dryRun;
    W(W_RANGE)->text = L"近 " + std::to_wstring(app.chartN) + L" 次";
    W(W_SAVE)->text = app.unsaved ? L"儲存設定 *" : L"儲存設定";
    Widget* c = W(W_CLEAN);
    c->text = app.busy ? L"清理中…" : L"立即清理";
    c->enabled = !app.busy;
    app.dirty = true;
}

int Hit(int px, int py) {
    float lx = px / app.s - theme::kGlow, ly = py / app.s - theme::kGlow;
    for (int i = (int)app.ws.size() - 1; i >= 0; i--) {
        const Widget& w = app.ws[i];
        if (!w.enabled || w.type == WT::Label) continue;
        if (lx >= w.r.X && lx < w.r.X + w.r.Width && ly >= w.r.Y && ly < w.r.Y + w.r.Height) return i;
    }
    return -1;
}

// ------------------------------------------------------------ actions

void ShowWindowFront() {
    Config disk;
    std::wstring err;
    if (LoadConfig(app.cfgPath, disk, err) == LoadResult::Ok) app.cfg.stats = app.saved.stats = disk.stats;
    ShowWindow(app.hwnd, SW_SHOW);
    SetForegroundWindow(app.hwnd);
    app.dirty = true;
}

void ApplySettings() {
    std::wstring err, e;
    bool ok = true;
    if (!SetAutostart(app.cfg.autostart, ExePath(), e)) { ok = false; err += e + L" "; }
    e.clear();
    if (!ApplySchedule(app.cfg, e)) { ok = false; err += e + L" "; }
    e.clear();
    app.cfg.dryRun = app.dryRun;
    app.cfg.chartPoints = app.chartN;
    if (!SaveSettings(app.cfgPath, app.cfg, e)) { ok = false; err += e; }
    if (ok) { app.saved = app.cfg; app.unsaved = false; app.settingsDirty = false; }
    Sync();
    SetStatus(ok ? L"已儲存至 " + app.cfgPath + L"，並套用排程與開機啟動" : L"儲存/套用失敗: " + err);
}

void StartClean() {
    if (app.busy) return;
    if (app.worker.joinable()) app.worker.join();
    HANDLE lock = TryCleanLock();
    if (!lock) {
        const wchar_t* m = L"另一個清理（排程或 CLI）正在進行，請稍後再試";
        SetStatus(m);
        app.tray.Balloon(L"未執行清理", m);
        return;
    }
    Options o;
    o.dryRun = app.saved.dryRun;  // only saved settings take effect
    Config copy = app.saved;
    app.busy = true;
    app.cancel = false;
    app.pct = 0;
    SetStatus(std::wstring(o.dryRun ? L"預覽中…" : L"清理中…") + (app.unsaved ? L"（使用已儲存的設定，未儲存的變更不生效）" : L""));
    Sync();
    app.worker = std::thread([copy, o, lock]() {
        Summary sm = RunClean(copy, o, [](const std::wstring& m) { SetStatus(m); }, &app.cancel,
                              [](int p) { app.pct = p; app.dirty = true; });
        CloseHandle(lock);
        {
            std::lock_guard<std::mutex> lk(app.mu);
            app.last = sm;
        }
        PostMessageW(app.hwnd, WM_APP_DONE, o.dryRun ? 1 : 0, 0);
    });
}

void OnDone(bool dry) {
    if (app.worker.joinable()) app.worker.join();
    Summary sm;
    {
        std::lock_guard<std::mutex> lk(app.mu);
        sm = app.last;
    }
    app.busy = false;
    app.haveLast = true;
    app.lastDry = dry;
    std::wstring line = SummaryLine(sm, dry);
    if (!dry) {
        std::wstring err;
        // appends to the file as it is now: unsaved edits stay out, records from CLI runs stay in
        if (!AppendStat(app.cfgPath, app.saved, {NowIso(), sm.bytes}, err)) line += L"  (設定檔寫入失敗: " + err + L")";
        app.cfg.stats = app.saved.stats;
    }
    WriteRunLog(app.cfgPath, line, app.cfg.logRetentionDays);
    SetStatus(line);
    app.tray.Balloon(dry ? L"預覽完成" : L"清理完成", line.c_str());
    Sync();
}

void Activate(int id) {
    Config& c = app.cfg;
    if (id >= W_ITEM0 && id < W_ITEM0 + kItemCount) {
        const wchar_t* iid = kItemDefs[id - W_ITEM0].id;
        c.SetItem(iid, !c.ItemChecked(iid));
    } else if (id >= W_BROWSER0 && id < W_BROWSER0 + kBrowserCount) {
        const wchar_t* bid = kBrowserDefs[id - W_BROWSER0].id;
        c.SetBrowser(bid, !c.BrowserEnabled(bid));
    } else if (id >= W_DAY0 && id < W_DAY0 + 7) {
        std::wstring out;
        for (int i = 0; i < 7; i++) {
            bool on = DayOn(c.schedDays, kDayCodes[i]);
            if (i == id - W_DAY0) on = !on;
            if (on) out += (out.empty() ? L"" : L",") + std::wstring(kDayCodes[i]);
        }
        if (!out.empty()) { c.schedDays = out; app.settingsDirty = true; }
    } else {
        switch (id) {
            case W_SCHED_EN: c.schedEnabled = !c.schedEnabled; app.settingsDirty = true; break;
            case W_SCHED_TYPE: c.schedType = c.schedType == L"weekly" ? L"daily" : L"weekly"; app.settingsDirty = true; break;
            case W_HOUR_DN: c.schedHour = (c.schedHour + 23) % 24; app.settingsDirty = true; break;
            case W_HOUR_UP: c.schedHour = (c.schedHour + 1) % 24; app.settingsDirty = true; break;
            case W_MIN_DN: c.schedMin = (c.schedMin + 55) % 60; app.settingsDirty = true; break;
            case W_MIN_UP: c.schedMin = (c.schedMin + 5) % 60; app.settingsDirty = true; break;
            case W_AGE_DN: c.minAgeHours = StepAgeDays((c.minAgeHours + 23) / 24, -1) * 24; break;
            case W_AGE_UP: c.minAgeHours = StepAgeDays((c.minAgeHours + 23) / 24, +1) * 24; break;
            case W_AUTOSTART: c.autostart = !c.autostart; app.settingsDirty = true; break;
            case W_DRYRUN: app.dryRun = !app.dryRun; break;
            case W_ALL: for (auto& d : kItemDefs) c.SetItem(d.id, true); break;
            case W_NONE: for (auto& d : kItemDefs) c.SetItem(d.id, false); break;
            case W_DEFAULT: for (auto& d : kItemDefs) c.SetItem(d.id, d.defChecked); break;
            case W_RANGE: app.chartN = app.chartN == 14 ? 7 : 14; break;
            case W_CLEAN: StartClean(); break;
            case W_SAVE: ApplySettings(); break;
            case W_MINI: ShowWindow(app.hwnd, SW_HIDE); break;
            case W_CLOSE: PostMessageW(app.hwnd, WM_CLOSE, 0, 0); break;
        }
    }
    if (id != W_CLOSE && id != W_SAVE && id != W_CLEAN && id != W_MINI) {
        app.unsaved = true;  // nothing is written or applied until 儲存設定
        SetStatus(L"有未儲存的變更，按「儲存設定」才會生效");
    }
    Sync();
}

void MoveFocus(int dir) {
    std::vector<int> order;
    for (int i = 0; i < (int)app.ws.size(); i++)
        if (app.ws[i].enabled && app.ws[i].type != WT::Label) order.push_back(i);
    if (order.empty()) return;
    int pos = -1;
    for (int i = 0; i < (int)order.size(); i++) if (order[i] == app.focus) pos = i;
    pos = pos < 0 ? (dir > 0 ? 0 : (int)order.size() - 1) : (pos + dir + (int)order.size()) % (int)order.size();
    app.focus = order[pos];
    app.dirty = true;
}

// ------------------------------------------------------------ rendering

void MakeFonts() {
    const float k = app.s;
    app.fUi.reset(new G::Font(app.famUi.get(), theme::kFontPx * k, G::FontStyleRegular, G::UnitPixel));
    app.fUiB.reset(new G::Font(app.famUi.get(), theme::kFontPx * k, G::FontStyleBold, G::UnitPixel));
    app.fMono.reset(new G::Font(app.famMono.get(), theme::kFontPx * k, G::FontStyleRegular, G::UnitPixel));
    app.fBig.reset(new G::Font(app.famMono.get(), theme::kBigPx * k, G::FontStyleBold, G::UnitPixel));
}

void SectionLabel(G::Graphics& g, const wchar_t* text, float x, float y) {
    G::GraphicsPath p;
    RoundPath(p, S(Lr(x, y + 5, 3, 16)), 1.5f * app.s);
    G::SolidBrush b(theme::Amber());
    g.FillPath(&b, &p);
    Txt(g, text, *app.fUiB, theme::Text2(), S(Lr(x + 12, y, 200, 26)));
}

void PanelBox(G::Graphics& g, const G::RectF& logical) {
    G::GraphicsPath p;
    G::RectF r = S(logical);
    RoundPath(p, r, 10 * app.s);
    G::SolidBrush b(G::Color(16, 255, 255, 255));
    G::Pen pen(G::Color(28, 255, 255, 255), 1.0f);
    g.FillPath(&b, &p);
    g.DrawPath(&pen, &p);
}

void RenderBase() {
    G::Graphics g(app.base.get());
    g.SetSmoothingMode(G::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(G::TextRenderingHintAntiAlias);
    g.Clear(G::Color(0, 0, 0, 0));
    const float k = app.s, gl = theme::kGlow * k;
    G::RectF card(gl, gl, theme::kContentW * k, theme::kContentH * k);
    const float rad = theme::kRadius * k;

    // warm amber glow: concentric translucent rings fading outwards
    for (int i = theme::kGlow; i >= 1; i--) {
        float t = 1.0f - (float)(i - 1) / theme::kGlow;
        BYTE a = (BYTE)(46.0f * t * t + 2.0f);
        G::Pen pen(theme::AmberGlow(a), 2.0f * k);
        G::RectF rr(card.X - i * k, card.Y - i * k, card.Width + 2 * i * k, card.Height + 2 * i * k);
        G::GraphicsPath p;
        RoundPath(p, rr, rad + i * k);
        g.DrawPath(&pen, &p);
    }

    // card: deep navy, subtle vertical gradient, 1px border
    G::GraphicsPath cp;
    RoundPath(cp, card, rad);
    G::LinearGradientBrush gb(G::PointF(card.X, card.Y), G::PointF(card.X, card.GetBottom()), theme::NavyTop(), theme::Navy());
    g.FillPath(&gb, &cp);
    G::Pen border(theme::Border(), 1.0f);
    g.DrawPath(&border, &cp);

    // title
    if (app.logo) {
        G::RectF lr = S(Lr(16, 10, 28, 28));
        g.SetInterpolationMode(G::InterpolationModeHighQualityBicubic);
        g.DrawImage(app.logo.get(), lr);
    }
    Txt(g, L"瀏覽器與系統暫存清理工具", *app.fUiB, theme::Amber(), S(Lr(54, 0, 480, 48)));
    G::Pen line(G::Color(24, 255, 255, 255), 1.0f);
    G::RectF t0 = S(Lr(0, 48, 0, 0));
    g.DrawLine(&line, card.X + 16 * k, t0.Y, card.GetRight() - 16 * k, t0.Y);
    G::RectF t1 = S(Lr(0, 618, 0, 0));
    g.DrawLine(&line, card.X + 16 * k, t1.Y, card.GetRight() - 16 * k, t1.Y);

    SectionLabel(g, L"清理項目", 20, 56);
    SectionLabel(g, L"目標瀏覽器", 440, 56);
    SectionLabel(g, L"排程與啟動", 440, 230);

    PanelBox(g, Lr(20, 392, 360, 170));
    PanelBox(g, Lr(400, 392, 360, 170));
    Txt(g, L"近期清理量", *app.fUiB, theme::Text2(), S(Lr(416, 396, 200, 30)));

    // chart grid (plot = 484,428 280x104 logical)
    G::Pen grid(G::Color(26, 255, 255, 255), 1.0f);
    for (int i = 0; i < 3; i++) {
        G::RectF y = S(Lr(0, 428.f + i * 52, 0, 0));
        g.DrawLine(&grid, S(Lr(484, 0, 0, 0)).X, y.Y, S(Lr(744, 0, 0, 0)).X, y.Y);
    }
}

G::Color Fade(const G::Color& c, bool enabled) {
    return enabled ? c : G::Color((BYTE)(c.GetAlpha() * 0.42), c.GetR(), c.GetG(), c.GetB());
}

void DrawWidget(G::Graphics& g, int idx) {
    const Widget& w = app.ws[idx];
    const float k = app.s;
    const bool hov = idx == app.hover, prs = idx == app.press && hov, foc = idx == app.focus;
    G::RectF r = S(w.r);

    auto fillRound = [&](const G::RectF& rc, float radius, const G::Color& fill, const G::Color* stroke) {
        G::GraphicsPath p;
        RoundPath(p, rc, radius);
        G::SolidBrush b(fill);
        g.FillPath(&b, &p);
        if (stroke) {
            G::Pen pen(*stroke, 1.2f * k);
            g.DrawPath(&pen, &p);
        }
    };

    switch (w.type) {
        case WT::Check: {
            float bs = 18 * k;
            G::RectF box(r.X + 4 * k, r.Y + (r.Height - bs) / 2, bs, bs);
            G::Color stroke = (hov || foc) ? theme::Amber() : theme::Text2(150);
            fillRound(box, 4 * k, w.checked ? Fade(theme::Amber(), w.enabled) : G::Color(26, 255, 255, 255), &stroke);
            if (w.checked) {
                G::Pen tick(theme::Navy(), 2.4f * k);
                tick.SetLineJoin(G::LineJoinRound);
                tick.SetStartCap(G::LineCapRound);
                tick.SetEndCap(G::LineCapRound);
                G::PointF pts[3] = {{box.X + 4 * k, box.Y + 9.5f * k}, {box.X + 7.5f * k, box.Y + 13 * k}, {box.X + 14 * k, box.Y + 5 * k}};
                g.DrawLines(&tick, pts, 3);
            }
            Txt(g, w.text, *app.fUi, hov ? theme::Amber() : Fade(theme::Text2(), w.enabled),
                G::RectF(r.X + 30 * k, r.Y, r.Width - 30 * k, r.Height));
            break;
        }
        case WT::Label:
            Txt(g, w.text, (w.id == W_TIMELBL || w.id == W_AGELBL || w.id == W_AGETXT) ? *app.fUi : *app.fMono, theme::Text2(), r,
                (w.id == W_COLON || w.id == W_AGETXT) ? G::StringAlignmentCenter : G::StringAlignmentNear);
            break;
        case WT::TitleBtn: {
            G::Color glyph = theme::Text2();
            if (hov) fillRound(r, 8 * k, w.id == W_CLOSE ? theme::Danger(210) : G::Color(40, 255, 255, 255), nullptr);
            if (hov && w.id == W_CLOSE) glyph = G::Color(255, 255, 255, 255);
            G::Pen pen(glyph, 1.8f * k);
            pen.SetStartCap(G::LineCapRound);
            pen.SetEndCap(G::LineCapRound);
            float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, d = 5.5f * k;
            if (w.id == W_MINI) g.DrawLine(&pen, cx - d, cy + 3 * k, cx + d, cy + 3 * k);
            else { g.DrawLine(&pen, cx - d, cy - d, cx + d, cy + d); g.DrawLine(&pen, cx + d, cy - d, cx - d, cy + d); }
            break;
        }
        case WT::Button:
        case WT::Chip: {
            int role = w.role;
            bool isDay = w.id >= W_DAY0 && w.id < W_DAY0 + 7;
            G::Color fill, stroke, text;
            if (isDay && w.checked) { fill = theme::Amber(prs ? 215 : 255); stroke = theme::Amber(); text = theme::Navy(); }
            else if (isDay) { fill = G::Color(hov ? 34 : 14, 255, 255, 255); stroke = G::Color(70, 203, 213, 225); text = theme::Text2(); }
            else if (role == 0) { fill = prs ? G::Color(255, 224, 170, 70) : (hov ? theme::Amber(255) : theme::Amber(235)); stroke = theme::Amber(); text = theme::Navy(); }
            else if (role == 1) { fill = theme::Blue(prs ? 90 : (hov ? 70 : 38)); stroke = theme::Blue(200); text = G::Color(255, 219, 234, 254); }
            else { fill = G::Color(prs ? 40 : (hov ? 30 : 14), 255, 255, 255); stroke = G::Color(70, 203, 213, 225); text = theme::Text2(); }
            fill = Fade(fill, w.enabled); stroke = Fade(stroke, w.enabled); text = Fade(text, w.enabled);
            fillRound(r, (w.type == WT::Chip ? 8.f : 9.f) * k, fill, &stroke);
            Txt(g, w.text, role == 0 && w.type == WT::Button ? *app.fUiB : *app.fUi, text, r, G::StringAlignmentCenter);
            break;
        }
    }
    if (foc) {
        G::RectF fr = r;
        if (w.type == WT::Check) fr = G::RectF(r.X, r.Y + 2 * k, r.Width - 4 * k, r.Height - 4 * k);
        else fr = G::RectF(r.X - 2 * k, r.Y - 2 * k, r.Width + 4 * k, r.Height + 4 * k);
        G::Pen fp(theme::Amber(170), 1.2f * k);
        fp.SetDashStyle(G::DashStyleDash);
        G::GraphicsPath p;
        RoundPath(p, fr, 8 * k);
        g.DrawPath(&fp, &p);
    }
}

void DrawSummary(G::Graphics& g) {
    const float k = app.s;
    Summary sm;
    bool have, dry;
    {
        std::lock_guard<std::mutex> lk(app.mu);
        sm = app.last;
        have = app.haveLast;
        dry = app.lastDry;
    }
    bool busy = app.busy;
    std::wstring cap = busy ? L"處理中…" : (have && dry ? L"預覽：可釋放容量（未刪除）" : L"本次釋放容量");
    Txt(g, cap, *app.fUiB, theme::Text2(), S(Lr(36, 398, 330, 26)));
    std::wstring big = busy ? std::to_wstring(app.pct.load()) + L"%" : (have ? FormatBytes(sm.bytes) : L"—");
    Txt(g, big, *app.fBig, theme::Amber(), S(Lr(36, 426, 330, 44)));
    if (busy) {
        G::RectF tr = S(Lr(36, 486, 328, 6));
        G::GraphicsPath p;
        RoundPath(p, tr, 3 * k);
        G::SolidBrush track(G::Color(30, 255, 255, 255));
        g.FillPath(&track, &p);
        G::GraphicsState st = g.Save();
        g.SetClip(&p);
        G::SolidBrush seg(theme::Amber());
        g.FillRectangle(&seg, tr.X, tr.Y, tr.Width * app.pct.load() / 100.0f, tr.Height);  // determinate bar
        g.Restore(st);
    } else if (have) {
        wchar_t b[96];
        swprintf(b, 96, L"檔案 %-6u 略過 %u", sm.files, sm.skipped);
        Txt(g, b, *app.fMono, theme::Text2(), S(Lr(36, 480, 330, 24)));
        swprintf(b, 96, L"失敗 %-6u 資料庫/設定 %u", sm.failed, sm.dbOps);
        Txt(g, b, *app.fMono, theme::Text2(), S(Lr(36, 504, 330, 24)));
        swprintf(b, 96, L"耗時 %.2f s", sm.ms / 1000.0);
        Txt(g, b, *app.fMono, theme::Text2(), S(Lr(36, 528, 330, 24)));
    } else {
        Txt(g, L"尚未執行", *app.fUi, theme::Text2(150), S(Lr(36, 480, 330, 24)));
    }
}

void DrawChart(G::Graphics& g) {
    const float k = app.s;
    const auto& st = app.cfg.stats;
    int n = (int)std::min<size_t>(st.size(), (size_t)app.chartN);
    G::RectF plot = S(Lr(484, 428, 260, 104));
    if (n == 0) {
        Txt(g, L"尚無清理紀錄", *app.fUi, theme::Text2(150), plot, G::StringAlignmentCenter);
        return;
    }
    size_t first = st.size() - (size_t)n;
    uint64_t mx = 1;
    for (int i = 0; i < n; i++) mx = std::max<uint64_t>(mx, st[first + i].bytes);
    Txt(g, FormatBytes(mx), *app.fMono, theme::Text2(), S(Lr(404, 418, 76, 20)), G::StringAlignmentFar);
    Txt(g, L"0 B", *app.fMono, theme::Text2(), S(Lr(404, 522, 76, 20)), G::StringAlignmentFar);
    std::vector<G::PointF> pts;
    for (int i = 0; i < n; i++) {
        float x = n == 1 ? plot.X + plot.Width / 2 : plot.X + plot.Width * i / (float)(n - 1);
        float y = plot.GetBottom() - plot.Height * (float)((double)st[first + i].bytes / (double)mx);
        pts.push_back(G::PointF(x, y));
    }
    G::GraphicsState state = g.Save();
    g.SetClip(G::RectF(plot.X - 8 * k, plot.Y - 8 * k, plot.Width + 16 * k, plot.Height + 16 * k));
    G::Pen pen(theme::Blue(), 2.2f * k);
    pen.SetLineJoin(G::LineJoinRound);
    if (n >= 3) g.DrawCurve(&pen, pts.data(), n, 0.4f);   // smooth curve through all points
    else if (n == 2) g.DrawLine(&pen, pts[0], pts[1]);
    G::SolidBrush dot(theme::Amber());
    G::Pen ring(theme::Navy(), 1.5f * k);
    for (auto& p : pts) {
        g.FillEllipse(&dot, p.X - 4 * k, p.Y - 4 * k, 8 * k, 8 * k);
        g.DrawEllipse(&ring, p.X - 4 * k, p.Y - 4 * k, 8 * k, 8 * k);
    }
    g.Restore(state);
    auto date = [&](int i) { std::wstring t = st[first + i].time; return t.size() >= 10 ? t.substr(5, 5) : t; };
    Txt(g, date(0), *app.fMono, theme::Text2(), S(Lr(484, 536, 100, 20)));
    if (n > 1) Txt(g, date(n - 1), *app.fMono, theme::Text2(), S(Lr(644, 536, 100, 20)), G::StringAlignmentFar);
}

void RenderFrame() {
    if (app.baseDirty) { RenderBase(); app.baseDirty = false; }
    G::Graphics g(app.frame.get());
    g.SetSmoothingMode(G::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(G::TextRenderingHintAntiAlias);
    g.SetCompositingMode(G::CompositingModeSourceCopy);
    g.DrawImage(app.base.get(), G::Rect(0, 0, app.pw, app.ph), 0, 0, app.pw, app.ph, G::UnitPixel);
    g.SetCompositingMode(G::CompositingModeSourceOver);
    DrawSummary(g);
    DrawChart(g);
    for (int i = 0; i < (int)app.ws.size(); i++) DrawWidget(g, i);
    Txt(g, GetStatus(), *app.fUi, theme::Text2(230), S(Lr(20, 624, 740, 28)), G::StringAlignmentNear,
        G::StringAlignmentCenter, true);
}

void Present() {
    G::BitmapData bd;
    G::Rect rc(0, 0, app.pw, app.ph);
    if (app.frame->LockBits(&rc, G::ImageLockModeRead, PixelFormat32bppPARGB, &bd) != G::Ok) return;
    for (int y = 0; y < app.ph; y++)
        memcpy((BYTE*)app.bits + (size_t)y * app.pw * 4, (BYTE*)bd.Scan0 + (ptrdiff_t)y * bd.Stride, (size_t)app.pw * 4);
    app.frame->UnlockBits(&bd);
    POINT src = {0, 0};
    SIZE sz = {app.pw, app.ph};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    HDC scr = GetDC(nullptr);
    UpdateLayeredWindow(app.hwnd, scr, nullptr, &sz, app.mem, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(nullptr, scr);
}

void Render() {
    if (!app.hwnd || !IsWindowVisible(app.hwnd) || !app.frame) return;
    RenderFrame();
    Present();
}

void CalcSize(UINT dpi) {
    app.s = dpi / 96.0f;
    app.pw = (int)lround((theme::kContentW + 2 * theme::kGlow) * app.s);
    app.ph = (int)lround((theme::kContentH + 2 * theme::kGlow) * app.s);
}

void Rebuild(UINT dpi) {
    CalcSize(dpi);
    app.base.reset();
    app.frame.reset();
    if (!app.mem) app.mem = CreateCompatibleDC(nullptr);
    if (app.dib) { SelectObject(app.mem, app.oldBmp); DeleteObject(app.dib); app.dib = nullptr; }
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = app.pw;
    bi.bmiHeader.biHeight = -app.ph;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    app.dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &app.bits, nullptr, 0);
    app.oldBmp = SelectObject(app.mem, app.dib);
    app.base.reset(new G::Bitmap(app.pw, app.ph, PixelFormat32bppPARGB));
    app.frame.reset(new G::Bitmap(app.pw, app.ph, PixelFormat32bppPARGB));
    MakeFonts();
    app.baseDirty = true;
    app.dirty = true;
}

HICON LoadAppIcon(HINSTANCE hi, int cx, int cy) {
    return (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR);
}

// Decodes the embedded logo.png (RCDATA 2) into a self-contained bitmap.
void LoadLogo(HINSTANCE hi) {
    HRSRC r = FindResourceW(hi, MAKEINTRESOURCEW(2), RT_RCDATA);
    if (!r) return;
    HGLOBAL g = LoadResource(hi, r);
    const void* data = g ? LockResource(g) : nullptr;
    DWORD n = SizeofResource(hi, r);
    if (!data || !n) return;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, n);
    if (!mem) return;
    memcpy(GlobalLock(mem), data, n);
    GlobalUnlock(mem);
    IStream* st = nullptr;
    if (SUCCEEDED(CreateStreamOnHGlobal(mem, TRUE, &st))) {
        G::Bitmap src(st);
        if (src.GetLastStatus() == G::Ok) {
            app.logo.reset(new G::Bitmap((INT)src.GetWidth(), (INT)src.GetHeight(), PixelFormat32bppPARGB));
            G::Graphics gg(app.logo.get());
            gg.SetCompositingMode(G::CompositingModeSourceCopy);
            gg.DrawImage(&src, 0, 0, (INT)src.GetWidth(), (INT)src.GetHeight());
        }
        st->Release();
    } else {
        GlobalFree(mem);
    }
}

void CloseApp() {
    app.cancel = true;
    if (app.worker.joinable()) app.worker.join();
    app.tray.Remove();  // unsaved changes are discarded on purpose
    KillTimer(app.hwnd, kTimerId);
    DestroyWindow(app.hwnd);
}

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == ShowMeMessage()) { ShowWindowFront(); Render(); return 0; }
    if (app.msgTaskbar && m == app.msgTaskbar) { app.tray.Add(h, app.icon, L"瀏覽器與系統暫存清理工具"); return 0; }
    switch (m) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(h, &ps);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_NCHITTEST: {
            POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(h, &pt);
            float lx = pt.x / app.s - theme::kGlow, ly = pt.y / app.s - theme::kGlow;
            if (ly >= 0 && ly < 48 && lx >= 0 && lx < theme::kContentW && Hit(pt.x, pt.y) < 0) return HTCAPTION;
            return HTCLIENT;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, app.hover >= 0 ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_TIMER:
            if (wp == kTimerId) {
                if (app.busy) app.dirty = true;
                if (app.dirty.exchange(false)) Render();
            }
            return 0;
        case WM_MOUSEMOVE: {
            if (!app.tracking) {
                TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
                TrackMouseEvent(&t);
                app.tracking = true;
            }
            int nh = Hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            if (nh != app.hover) { app.hover = nh; app.dirty = true; }
            return 0;
        }
        case WM_MOUSELEAVE:
            app.tracking = false;
            app.hover = -1;
            app.dirty = true;
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(h);
            SetCapture(h);
            app.focus = -1;
            app.press = Hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            app.dirty = true;
            return 0;
        case WM_LBUTTONUP: {
            ReleaseCapture();
            int up = Hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            int pr = app.press;
            app.press = -1;
            app.dirty = true;
            if (pr >= 0 && up == pr) Activate(app.ws[pr].id);
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_TAB) MoveFocus((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
            else if (wp == VK_SPACE) { if (app.focus >= 0) Activate(app.ws[app.focus].id); }
            else if (wp == VK_RETURN) {
                if (app.focus >= 0 && app.ws[app.focus].type != WT::Check) Activate(app.ws[app.focus].id);
                else StartClean();
            }
            return 0;
        case WM_DPICHANGED: {
            const RECT* r = reinterpret_cast<const RECT*>(lp);
            Rebuild(HIWORD(wp));
            SetWindowPos(h, nullptr, r->left, r->top, app.pw, app.ph, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SIZE:
            app.dirty = true;
            return 0;
        case WM_TRAYICON:
            if (LOWORD(lp) == WM_LBUTTONUP || LOWORD(lp) == WM_LBUTTONDBLCLK) { ShowWindowFront(); Render(); }
            else if (LOWORD(lp) == WM_RBUTTONUP) app.tray.ShowMenu(h);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == IDM_TRAY_SHOW) { ShowWindowFront(); Render(); }
            else if (LOWORD(wp) == IDM_TRAY_RUN) StartClean();
            else if (LOWORD(wp) == IDM_TRAY_EXIT) CloseApp();
            return 0;
        case WM_APP_DONE:
            OnDone(wp != 0);
            return 0;
        case WM_CLOSE:
            CloseApp();
            return 0;
        case WM_ENDSESSION:
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

}  // namespace

int RunGui(HINSTANCE hInst, const std::wstring& configPath, bool startHidden) {
    app.cfgPath = configPath;
    std::wstring err;
    LoadResult lr = LoadConfig(configPath, app.cfg, err);
    if (lr == LoadResult::Invalid) {
        CopyFileW(configPath.c_str(), (configPath + L".bad").c_str(), FALSE);  // keep the broken file
        SetStatus(L"設定檔異常，已改用預設值（原檔備份為 .bad）: " + err);
    } else if (lr == LoadResult::Missing) {
        SetStatus(L"就緒（尚無設定檔，使用預設值）");
    } else {
        SetStatus(L"就緒");
    }
    app.cfg.autostart = GetAutostart();
    app.dryRun = app.cfg.dryRun;
    app.chartN = app.cfg.chartPoints;
    app.saved = app.cfg;

    app.famUi.reset(new G::FontFamily(theme::kUiFont));
    app.famMono.reset(new G::FontFamily(theme::kMonoFont));
    if (app.famMono->GetLastStatus() != G::Ok) app.famMono.reset(new G::FontFamily(theme::kMonoFallback));
    app.icon = LoadAppIcon(hInst, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
    app.iconBig = LoadAppIcon(hInst, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
    LoadLogo(hInst);
    app.msgTaskbar = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = app.iconBig;
    wc.hIconSm = app.icon;
    wc.lpszClassName = kGuiClass;
    RegisterClassExW(&wc);

    UINT dpi = GetDpiForSystem();
    CalcSize(dpi);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - app.pw) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - app.ph) / 2;
    app.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_APPWINDOW, kGuiClass, L"瀏覽器與系統暫存清理工具",
                               WS_POPUP | WS_CLIPCHILDREN, x, y, app.pw, app.ph, nullptr, nullptr, hInst, nullptr);
    if (!app.hwnd) return 1;
    UINT real = GetDpiForWindow(app.hwnd);
    if (real == 0) real = dpi;
    Rebuild(real);
    if (real != dpi) SetWindowPos(app.hwnd, nullptr, x, y, app.pw, app.ph, SWP_NOZORDER | SWP_NOACTIVATE);
    {
        std::vector<BrowserTarget> ts = ResolveTargets(app.cfg);  // first kBrowserCount entries are the built-ins
        for (int i = 0; i < kBrowserCount && i < (int)ts.size(); i++)
            for (auto& r : ts[i].roots) if (IsDirW(r)) app.installed[i] = true;
    }
    BuildWidgets();
    Sync();
    app.tray.Add(app.hwnd, app.icon, L"瀏覽器與系統暫存清理工具");
    SetTimer(app.hwnd, kTimerId, kTimerMs, nullptr);
    if (!startHidden) {
        ShowWindow(app.hwnd, SW_SHOW);
        SetForegroundWindow(app.hwnd);
        Render();
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    app.base.reset();
    app.frame.reset();
    app.fUi.reset(); app.fUiB.reset(); app.fMono.reset(); app.fBig.reset();
    app.famUi.reset(); app.famMono.reset();
    if (app.mem) {
        if (app.dib) { SelectObject(app.mem, app.oldBmp); DeleteObject(app.dib); }
        DeleteDC(app.mem);
    }
    if (app.icon) DestroyIcon(app.icon);
    if (app.iconBig) DestroyIcon(app.iconBig);
    app.logo.reset();
    return (int)msg.wParam;
}
