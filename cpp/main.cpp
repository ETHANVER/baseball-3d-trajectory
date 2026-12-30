// 以兩部攝影機重建棒球三維軌跡與進壘點：視窗程式（Win32 視窗 + GDI+ 繪圖，免安裝）
#include <algorithm>
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <functional>
#include <memory>
#include "scene.h"
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
using namespace Gdiplus;
typedef std::wstring Str;

// 顏色各有固定意義
const Color cBack(18, 23, 21), cPanel(27, 35, 32), cInput(40, 51, 46), cLine(70, 84, 77), cText(238, 242, 236), cSub(166, 179, 172);
const Color cBall(255, 106, 85), cCam[2] = { Color(41, 166, 255), Color(112, 231, 255) }, cYes(245, 200, 59), cNo(123, 220, 166);
Color alpha(Color c, int a) { return Color((BYTE)a, c.GetR(), c.GetG(), c.GetB()); }

// ---------------------------------------------------------------- 欄位與版面
enum { KMH, CD, CS, CL, X0, Y0, Z0, TX, TZ, C1, C2 = C1 + 7, PX = C2 + 7, DT, MISS, SEED, HEIGHT, NF };    // C1、C2 各 7 欄：x y z 水平角 俯角 fx fy
struct Field { double lo, hi; int dec; double unit; HWND h; double exact; Str shown, used; bool bad; RectF box; };
#define CAM_FIELDS { -130, 130, 2, 1 }, { -40, 130, 2, 1 }, { .3, 40, 2, 1 }, { -360, 360, 2, 1 }, { -89, 89, 2, 1 }, { 300, 20000, 0, 1 }, { 300, 20000, 0, 1 }
Field fd[NF] = { { 80, 170, 1, 1 }, { .1, .6, 2, 1 }, { -.4, .4, 2, 1 }, { -.4, .4, 2, 1 }, { -1.5, 1.5, 2, 1 }, { 15.5, 17.5, 2, 1 }, { .3, 2.3, 2, 1 },
                 { -100, 100, 1, 100 }, { 0, 180, 1, 100 }, CAM_FIELDS, CAM_FIELDS, { 0, 5, 2, 1 }, { -30, 30, 2, 1 }, { 0, 70, 0, 1 }, { 1, 999999, 0, 1 }, { 140, 210, 0, 100 } };
enum { K_KIND, K_CAM1, K_CAM2, K_FPS, K_PLANE, K_RATE, K_SWEEP, NK };
enum { B_AIM1 = 300, B_AIM2, B_SYNC, B_CALC, B_SEED, B_RESET, B_PLAY, B_SAVE1, B_SAVE2, B_MANY, B_TAB = 320, ID_EDIT = 100, ID_COMBO = 200 };
const double FPS[] = { 30, 60, 120, 240, 480 }, RATE[] = { .05, .1, .25, 1 };
enum Kind { HEAD, NUMS, COMBO, CAMERA, CHECK, BUTTONS };
struct Row { Kind kind; const wchar_t* text; int first, n; double y; };
Row rows[] = { { HEAD, L"投球", -1 }, { COMBO, L"球種", K_KIND }, { NUMS, L"球速 km/h", KMH, 1 }, { NUMS, L"係數 D、S、L", CD, 3 }, { NUMS, L"出手 x、y、z m", X0, 3 }, { NUMS, L"目標 x、z cm", TX, 2 },
               { HEAD, L"攝影機一", 0 }, { CAMERA, L"", 0 }, { NUMS, L"位置 x、y、z m", C1, 3 }, { NUMS, L"水平角、俯角", C1 + 3, 2 }, { NUMS, L"焦距 fx、fy", C1 + 5, 2 },
               { HEAD, L"攝影機二", 1 }, { CAMERA, L"", 1 }, { NUMS, L"位置 x、y、z m", C2, 3 }, { NUMS, L"水平角、俯角", C2 + 3, 2 }, { NUMS, L"焦距 fx、fy", C2 + 5, 2 },
               { HEAD, L"影像條件", -1 }, { COMBO, L"每秒張數", K_FPS }, { NUMS, L"影像雜訊 像素", PX, 1 }, { NUMS, L"兩機時間差 ms", DT, 1 }, { CHECK, L"", 0 }, { NUMS, L"遺失影像 %", MISS, 1 }, { NUMS, L"亂數種子", SEED, 1 },
               { HEAD, L"判定", -1 }, { NUMS, L"打者身高 cm", HEIGHT, 1 }, { COMBO, L"量測平面", K_PLANE }, { BUTTONS, L"" } };
const wchar_t* HELP[][2] = {
    { L"座標", L"原點在本壘板尖端，x 向右（捕手視角）、y 指向投手、z 向上，單位 m。" },
    { L"未知數", L"出手位置、出手速度，以及阻力、側向、升力三個係數，共 9 個；兩機不同步時多 1 個時間差。" },
    { L"求解", L"影像座標對球路取泰勒一階後，每個像素座標是一條線性方程式。空氣力由前一次的速度以梯形法積分兩次，用正規方程與 Cholesky 分解求最小平方解，重複到係數不變。" },
    { L"進壘點", L"用割線法求球通過量測平面的時間。標準差由影像殘差與正規方程的反矩陣算出，不需事先知道雜訊大小。" },
    { L"判定", L"壓線量 = 球半徑 - 球心到好球帶的距離。大於 2 倍標準差判好球，小於負 2 倍判壞球，其餘為無法分辨。2 倍是本專題自訂的門檻。" },
    { L"好球帶", L"寬 17 吋，上緣為身高的 53.5%，下緣為 27%，在本壘板中間量測，依大聯盟 2026 年電子好球帶。" },
    { L"模擬影像", L"影像由四階 Runge-Kutta 產生的球路投影，再加常態雜訊。這一步只提供已知真值的測試資料，不是求解方法。" },
    { L"資料來源", L"攝影機 1 至 4 的位置、角度與焦距取自陳佳柔（2026）國立清華大學碩士論文；球種數值為 MLB Statcast 三天公開數值的右投平均。論文只用一部攝影機，本程式用兩部。" } };
const double LEFT = 304, RIGHT = 320, FOOT = 76;            // 未縮放的版面尺寸

HWND hMain, hCombo[NK], hBtn[40];
HFONT fEdit = nullptr;
HBRUSH brInput;
FontFamily *ffNum, *ffBold, *ffCjk;                         // 數字與英文用 Bahnschrift，中文用正黑體
double S = 1;                                               // 螢幕縮放比例
bool loading = false;                                       // 程式自己改欄位時不觸發計算

// ---------------------------------------------------------------- 計算結果
Input in;
std::unique_ptr<Case> cur;
double calcMs = 0;
bool stale = false;                                         // 最近一次輸入有誤，畫面留著上一次結果
Str message; bool alarm = false;
int page = 0;
struct Saved { bool on = false; V3 X{}; Str cell[4]; } saved[2];
std::vector<std::array<V2, 3>> cloud; double rmse[3];       // 重複模擬的誤差（cm）
Vec swX, swY; double bestX = 0, bestY = 0; int bestN = 0;   // 參數掃描
double now = 1; bool playing = false; ULONGLONG t0;
std::unique_ptr<Bitmap> base;                               // 不會動的畫面先畫好
RectF bar;                                                  // 時間軸

Str fmt(const wchar_t* f, ...) {
    wchar_t s[300];
    va_list a; va_start(a, f); vswprintf(s, 300, f, a); va_end(a);
    return s;
}
Str wide(const char* s) { wchar_t w[300]; MultiByteToWideChar(CP_UTF8, 0, s, -1, w, 300); return w; }
Str windowText(HWND h) { wchar_t s[100]; GetWindowText(h, s, 100); return s; }
int pick(int k) { return (int)SendMessage(hCombo[k], CB_GETCURSEL, 0, 0); }
void choose(int k, int i) { SendMessage(hCombo[k], CB_SETCURSEL, i, 0); }
const wchar_t* callText(int c) { return c > 0 ? L"好球" : c < 0 ? L"壞球" : L"無法分辨"; }

void write(int i, double v) {
    loading = true;
    fd[i].exact = v;                                        // 顯示取小數位，計算用原值
    SetWindowText(fd[i].h, fmt(L"%.*f", fd[i].dec, v * fd[i].unit).c_str());
    fd[i].shown = windowText(fd[i].h);
    loading = false;
}
Str labelOf(int i) {
    for (const Row& r : rows) if (r.kind == NUMS && i >= r.first && i < r.first + r.n) return r.text;
    return L"";
}
double value(int i) {
    Field& f = fd[i];
    Str s = windowText(f.h);
    f.bad = false;
    if (s == f.shown) return f.exact;
    wchar_t* end;
    double v = wcstod(s.c_str(), &end);
    while (*end == L' ') end++;
    if (s.empty() || *end || !(v >= f.lo && v <= f.hi)) {
        f.bad = true;
        throw fmt(L"「%s」要填 %g 到 %g 的數字", labelOf(i).c_str(), f.lo, f.hi);
    }
    return v / f.unit;
}
Input readInput() {
    Input q; double v[NF];
    for (int i = 0; i < NF; i++) v[i] = value(i);
    q.kmh = v[KMH]; q.cd = v[CD]; q.cs = v[CS]; q.cl = v[CL]; q.x0 = { v[X0], v[Y0], v[Z0] }; q.target = { v[TX], v[TZ] };
    for (int k = 0; k < 2; k++) { double* c = v + C1 + 7 * k; q.cam[k] = Camera({ c[0], c[1], c[2] }, c[3], c[4], c[5], c[6]); }
    q.fps = FPS[pick(K_FPS)]; q.px = v[PX]; q.dt = v[DT]; q.miss = v[MISS]; q.seed = (long long)v[SEED]; q.height = v[HEIGHT];
    q.sync = in.sync; q.yp = pick(K_PLANE) ? Y_PLATE : Y_MID;
    return q;
}

// 給定機位、張數與雜訊大小，預測進壘點標準差（cm）；用無雜訊影像求解，再由誤差傳遞算出
double spread(const Camera& c2, double fps, double px) {
    try {
        Fit f = fitPitch(observe(cur->truth, { in.cam[0], c2 }, fps, 0), aeroK());
        f.sigma = px;
        return 100 * std::hypot(plateDev(f, { 1, 0 }, in.yp), plateDev(f, { 0, 1 }, in.yp));
    } catch (Err&) { return NAN; }
}
void sweep() {
    swX.clear(); swY.clear();
    if (!cur) return;
    int k = pick(K_SWEEP);
    if (k == 0) {                                           // 先掃描找出最小點所在區間，再用黃金分割
        for (int d = 6; d <= 175; d = d == 6 ? 10 : d == 170 ? 175 : d + 10) swX.push_back(d);
        bestN = 0;
        auto f = [&](double d) { bestN++; return spread(swing(in.cam[0], in.cam[1], d), in.fps, in.px); };
        for (double d : swX) swY.push_back(f(d));
        size_t i = 0;
        for (size_t j = 0; j < swY.size(); j++) if (swY[j] < swY[i] || std::isnan(swY[i])) i = j;
        bestN = 0;
        bestX = goldenMin(f, swX[i ? i - 1 : 0], swX[std::min(i + 1, swX.size() - 1)], 0.05);
        int n = bestN - 2;                                  // 前兩次是起始點
        bestY = f(bestX); bestN = n;
        if (!(bestY <= swY[i])) { bestX = swX[i]; bestY = swY[i]; }
    } else if (k == 1) for (double f : FPS) { swX.push_back(f); swY.push_back(spread(in.cam[1], f, in.px)); }
    else for (double p = 0; p < 5.1; p += .5) { swX.push_back(p); swY.push_back(spread(in.cam[1], in.fps, p)); }
}
void repeatRuns(int n = 200) {                              // 每次換一組雜訊，比較三種方法
    cloud.clear();
    double K = aeroK(), sum[3] = {}; int cnt[3] = {};
    for (int i = 0; i < n; i++) {
        Rng g(in.seed + 1 + i);
        auto obs = observe(cur->truth, { in.cam[0], in.cam[1] }, in.fps, in.px, in.dt / 1000, in.miss / 100, &g);
        std::function<Cross()> f[3] = { [&] { return plate(fitPitch(obs, K, true, in.sync), in.yp); }, [&] { return plate(fitPitch(obs, K, false), in.yp); }, [&] { return fitTriangulate(obs, 2, in.yp); } };
        std::array<V2, 3> e;
        for (int k = 0; k < 3; k++) {
            try { V3 X = f[k]().X; e[k] = { 100 * (X[0] - cur->trueX[0]), 100 * (X[2] - cur->trueX[2]) }; sum[k] += e[k][0] * e[k][0] + e[k][1] * e[k][1]; cnt[k]++; }
            catch (Err&) { e[k] = { NAN, NAN }; }
        }
        cloud.push_back(e);
    }
    for (int k = 0; k < 3; k++) rmse[k] = cnt[k] ? std::sqrt(sum[k] / cnt[k]) : NAN;
}

void redraw() { base.reset(); InvalidateRect(hMain, nullptr, FALSE); }
void stopPlay() { playing = false; KillTimer(hMain, 1); SetWindowText(hBtn[B_PLAY - 300], L"播放"); }
void say(const Str& s, bool bad = false) { message = s; alarm = bad; }

void recalc() {
    stopPlay();
    try {
        for (Field& f : fd) f.used = windowText(f.h);
        Input q = readInput();
        LARGE_INTEGER a, b, w; QueryPerformanceFrequency(&w); QueryPerformanceCounter(&a);
        auto r = std::make_unique<Case>(runCase(q));
        QueryPerformanceCounter(&b);
        calcMs = 1000.0 * (b.QuadPart - a.QuadPart) / w.QuadPart;
        cur = std::move(r); in = q; stale = false; now = 1;
        cloud.clear();
        if (page == 2) sweep(); else swX.clear();
        double ang = viewAngle(q.cam[0], q.cam[1]);
        if (q.sync && cur->sdt > 1e-3) say(fmt(L"這組機位難以決定時間差（標準差 %.1f ms），請改用夾角較小的機位。", 1000 * cur->sdt));
        else if (!q.sync && q.dt) say(L"兩機不同步時，請勾選「一起求時間差」，否則進壘點會有偏差。");
        else if (ang < 8) say(fmt(L"兩機夾角只有 %.0f 度，進壘誤差會放大。", ang));
        else say(L"");
    } catch (const Str& s) { stale = true; say(s + L"。", true); }
    catch (const std::exception& e) {
        Str s = wide(e.what());
        stale = true;
        say(s + (s.find(L"太少") != Str::npos ? L"。請調整攝影機方向、焦距或每秒張數。" : s.find(L"正定") != Str::npos ? L"。請增加影像點或移動攝影機。" : L"。"), true);
    }
    redraw();
}

// ---------------------------------------------------------------- 繪圖工具
float px(double x) { return (float)(x * S); }
bool isCjk(wchar_t c) { return c >= 0x2E80; }

// 畫一行字，y 為文字中線；中文與數字英文用不同字型，逐段畫。ha：-1 靠左、0 置中、1 靠右
float text(Graphics& g, const Str& s, float x, float y, double size, Color c, int ha = -1, bool bold = false, bool draw = true) {
    if (ha >= 0 && draw) x -= text(g, s, 0, 0, size, c, -1, bold, false) * (ha == 0 ? 0.5f : 1.0f);
    float x0 = x, em = px(size), line = y + em * 0.36f;
    StringFormat sf(StringFormat::GenericTypographic());
    sf.SetFormatFlags(sf.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces | StringFormatFlagsNoWrap);
    SolidBrush br(c);
    for (size_t i = 0, j; i < s.size(); i = j) {
        for (j = i + 1; j < s.size() && isCjk(s[j]) == isCjk(s[i]); j++);
        bool cjk = isCjk(s[i]);
        FontFamily* ff = cjk ? ffCjk : bold ? ffBold : ffNum;
        int style = cjk && bold ? FontStyleBold : FontStyleRegular;
        Font f(ff, em, style, UnitPixel);
        RectF box;
        g.MeasureString(s.c_str() + i, (int)(j - i), &f, PointF(0, 0), &sf, &box);
        float top = line - em * ff->GetCellAscent(style) / ff->GetEmHeight(style);
        if (draw) g.DrawString(s.c_str() + i, (int)(j - i), &f, PointF(x, top), &sf, &br);
        x += box.Width;
        if (j < s.size() && s[j - 1] != ' ' && s[j] != ' ' && s[j - 1] < 0xFF00 && s[j] < 0xFF00) x += em * 0.08f;
    }
    return x - x0;
}
// 自動換行，標點不放在行首；回傳用掉的高度
float paragraph(Graphics& g, const Str& s, float x, float y, float width, double size, Color c) {
    float cx = 0, cy = y + px(size * 0.8);
    for (size_t i = 0, j; i < s.size(); i = j) {
        j = i + 1;
        if (!isCjk(s[i])) while (j < s.size() && !isCjk(s[j]) && s[j] != L' ') j++;
        while (j < s.size() && wcschr(L"，。、；）」", s[j])) j++;
        Str w = s.substr(i, j - i);
        float tw = text(g, w, 0, 0, size, c, -1, false, false);
        if (cx > 0 && cx + tw > width) { cx = 0; cy += px(size * 1.6); if (w == L" ") continue; }
        text(g, w, x + cx, cy, size, c);
        cx += tw;
    }
    return cy - y + px(size * 0.8);
}
void line(Graphics& g, double x1, double y1, double x2, double y2, Color c, double w, DashStyle d = DashStyleSolid) {
    Pen p(c, px(w)); p.SetDashStyle(d);
    g.DrawLine(&p, (float)x1, (float)y1, (float)x2, (float)y2);
}
void fill(Graphics& g, float x, float y, float w, float h, Color c) {
    SmoothingMode old = g.GetSmoothingMode();
    g.SetSmoothingMode(SmoothingModeNone);
    SolidBrush br(c); g.FillRectangle(&br, x, y, w, h);
    g.SetSmoothingMode(old);
}
void frame(Graphics& g, RectF r, Color c, double t = 1) {
    float d = std::max(1.0f, std::floor(px(t)));
    fill(g, r.X, r.Y, r.Width, d, c); fill(g, r.X, r.GetBottom() - d, r.Width, d, c);
    fill(g, r.X, r.Y, d, r.Height, c); fill(g, r.GetRight() - d, r.Y, d, r.Height, c);
}
// 記號：0 圓、1 方、2 叉、3 三角
void mark(Graphics& g, double x, double y, double r, Color c, int kind = 0, bool edge = false) {
    float d = px(r), a = (float)x, b = (float)y;
    SolidBrush br(c); Pen p(kind == 2 ? c : cText, px(1.3));
    if (kind == 0) { g.FillEllipse(&br, a - d, b - d, 2 * d, 2 * d); if (edge) g.DrawEllipse(&p, a - d, b - d, 2 * d, 2 * d); }
    if (kind == 1) g.FillRectangle(&br, a - d * .9f, b - d * .9f, 1.8f * d, 1.8f * d);
    if (kind == 2) { g.DrawLine(&p, a - d, b - d, a + d, b + d); g.DrawLine(&p, a - d, b + d, a + d, b - d); }
    if (kind == 3) { PointF q[3] = { { a, b - d }, { a - d, b + d * .8f }, { a + d, b + d * .8f } }; g.FillPolygon(&br, q, 3); }
}

struct Axis {                                               // 一個座標圖：畫面範圍與資料範圍
    RectF r; double x0, x1, y0, y1;
    double X(double v) const { return r.X + (v - x0) / (x1 - x0) * r.Width; }
    double Y(double v) const { return r.GetBottom() - (v - y0) / (y1 - y0) * r.Height; }
    void curve(Graphics& g, const std::vector<V2>& q, Color c, double w, DashStyle d = DashStyleSolid) const {
        std::vector<PointF> s;
        for (const V2& p : q) if (std::isfinite(p[1])) s.push_back({ (float)X(p[0]), (float)Y(p[1]) });
        if (s.size() < 2) return;
        Pen pen(c, px(w)); pen.SetLineJoin(LineJoinRound); pen.SetDashStyle(d);
        g.SetClip(r); g.DrawLines(&pen, s.data(), (int)s.size()); g.ResetClip();
    }
};
double niceStep(double range, double n) {
    double p = std::pow(10, std::floor(std::log10(range / n))), q = range / n / p;
    return p * (q < 1.5 ? 1 : q < 3.5 ? 2 : q < 7.5 ? 5 : 10);
}
void axes(Graphics& g, const Axis& a, const Str& title, const Str& xl, const Str& yl, bool boxed = false, const Vec* xt = nullptr, const std::vector<Str>* xs = nullptr) {
    const RectF& r = a.r;
    line(g, r.X, r.Y, r.X, r.GetBottom(), cLine, 1); line(g, r.X, r.GetBottom(), r.GetRight(), r.GetBottom(), cLine, 1);
    if (boxed) { line(g, r.X, r.Y, r.GetRight(), r.Y, cLine, 1); line(g, r.GetRight(), r.Y, r.GetRight(), r.GetBottom(), cLine, 1); }
    auto ticks = [](double lo, double hi, double n) {
        Vec t; double a = std::min(lo, hi), b = std::max(lo, hi), h = niceStep(b - a, n);
        for (double v = std::ceil(a / h - 1e-9) * h; v <= b + 1e-9 * h; v += h) t.push_back(std::fabs(v) < 1e-9 * h ? 0 : v);
        return t;
    };
    auto name = [](double v, double h) { return fmt(L"%.*f", h >= .999 ? 0 : h >= .0999 ? 1 : h >= .00999 ? 2 : 3, v); };
    Vec tx = xt ? *xt : ticks(a.x0, a.x1, r.Width / px(75)), ty = ticks(a.y0, a.y1, std::max(2.0f, r.Height / px(42)));
    double hx = tx.size() > 1 ? tx[1] - tx[0] : 1, hy = ty.size() > 1 ? ty[1] - ty[0] : 1;
    for (size_t i = 0; i < tx.size(); i++) {
        double x = a.X(tx[i]);
        line(g, x, r.GetBottom(), x, r.GetBottom() + px(4), cLine, 1);
        text(g, xs ? (*xs)[i] : name(tx[i], hx), (float)x, r.GetBottom() + px(13), 11.5, cSub, 0);
    }
    for (double v : ty) {
        double y = a.Y(v);
        line(g, r.X - px(4), y, r.X, y, cLine, 1);
        text(g, name(v, hy), r.X - px(8), (float)y, 11.5, cSub, 1);
    }
    text(g, xl, r.X + r.Width / 2, r.GetBottom() + px(30), 12, cSub, 0);
    GraphicsState st = g.Save();
    g.TranslateTransform(r.X - px(42), r.Y + r.Height / 2); g.RotateTransform(-90);
    text(g, yl, 0, 0, 12, cSub, 0);
    g.Restore(st);
    text(g, title, r.X, r.Y - px(12), 13, cText);
}
struct Key { const wchar_t* text; Color c; int kind; };     // kind：0 到 3 同記號，4 實線、5 虛線
void legend(Graphics& g, float right, float top, const std::vector<Key>& ks, bool across = false) {
    float w = 0, x, y = top + px(12);
    std::vector<float> tw;
    for (const Key& k : ks) { tw.push_back(text(g, k.text, 0, 0, 12, cText, -1, false, false) + px(38)); w = across ? w + tw.back() : std::max(w, tw.back()); }
    RectF b(right - w - px(10), top, w + px(10), across ? px(24) : px(6 + 18.0 * ks.size()));
    fill(g, b.X, b.Y, b.Width, b.Height, cPanel); frame(g, b, cLine);
    x = b.X + px(8);
    for (size_t i = 0; i < ks.size(); i++) {
        if (ks[i].kind < 4) mark(g, x + px(11), y, 4, ks[i].c, ks[i].kind);
        else line(g, x, y, x + px(22), y, ks[i].c, ks[i].kind == 4 ? 2.2 : 1.2, ks[i].kind == 5 ? DashStyleDash : DashStyleSolid);
        text(g, ks[i].text, x + px(28), y, 12, cText);
        if (across) x += tw[i]; else y += px(18);
    }
}

// ---------------------------------------------------------------- 各分頁
Axis axPath[2];
void drawPath(Graphics& g, RectF r) {
    std::vector<V3> P, Q;
    for (int i = 0; i <= 160; i++) { P.push_back(cur->fit.position(cur->p.t * i / 160)); Q.push_back(cur->truth.at(cur->p.t * i / 160)); }
    double y0 = std::min({ in.cam[0].C[1], in.cam[1].C[1], 0.0 }) - 1.5, y1 = std::max({ in.cam[0].C[1], in.cam[1].C[1], in.x0[1] }) + 1.5;
    float gap = px(66), H = r.Height - px(24) - gap - px(44), y = r.Y + px(24);
    for (int k = 0; k < 2; k++) {
        int c = 2 * k; double lo = 0, hi = 0;
        for (const V3& p : P) { lo = std::min(lo, p[c]); hi = std::max(hi, p[c]); }
        for (const Camera& q : in.cam) { lo = std::min(lo, q.C[c]); hi = std::max(hi, q.C[c]); }
        double m = std::max(.4, .08 * (hi - lo));
        Axis& a = axPath[k];
        a = { RectF(r.X + px(54), y, r.Width - px(66), H * (k ? .46f : .54f)), y0, y1, k ? 0 : lo - m, hi + m };
        y += a.r.Height + gap;
        axes(g, a, k ? L"側視" : L"俯視", k ? fmt(L"y (m)　量測平面在 %.3f m，出手點在右側", in.yp) : L"", k ? L"z (m)" : L"x (m)");
        line(g, a.X(in.yp), a.r.Y, a.X(in.yp), a.r.GetBottom(), cSub, 1, DashStyleDot);
        std::vector<V2> s, t;
        for (const V3& p : P) s.push_back({ p[1], p[c] });
        for (const V3& p : Q) t.push_back({ p[1], p[c] });
        a.curve(g, s, cBall, 2.6); a.curve(g, t, cText, 1, DashStyleDash);
        for (int i = 0; i < 2; i++) mark(g, a.X(in.cam[i].C[1]), a.Y(in.cam[i].C[c]), 6, cCam[i], i);
        if (!k) legend(g, a.r.GetRight(), a.r.Y, { { L"攝影機一", cCam[0], 0 }, { L"攝影機二", cCam[1], 1 }, { L"求得球路", cBall, 4 }, { L"模擬真值", cText, 5 } }, true);
    }
}
void drawMoving(Graphics& g) {                              // 目前時刻的球、兩條視線與時間軸
    V3 X = cur->fit.position(now * cur->p.t);
    for (int k = 0; k < 2; k++) {
        const Axis& a = axPath[k];
        for (int i = 0; i < 2; i++) line(g, a.X(in.cam[i].C[1]), a.Y(in.cam[i].C[2 * k]), a.X(X[1]), a.Y(X[2 * k]), cCam[i], 1);
        mark(g, a.X(X[1]), a.Y(X[2 * k]), 5.5, cBall, 0, true);
    }
    float y = bar.Y + bar.Height / 2, x = bar.X + (float)now * bar.Width;
    fill(g, bar.X, y - px(2), bar.Width, px(4), cInput); fill(g, bar.X, y - px(2), x - bar.X, px(4), cSub);
    fill(g, x - px(4), y - px(8), px(8), px(16), cText);
    text(g, fmt(L"%.0f ms　離板 %.2f m", 1000 * now * cur->p.t, X[1]), bar.GetRight() + px(14), y, 13, cText);
}
void drawImage(Graphics& g, RectF r) {
    float w = (r.Width - px(130)) / 2, h = std::min(w * 9 / 16, (r.Height - px(150)) * .55f);
    for (int k = 0; k < 2; k++) {
        const View& o = cur->obs[k];
        Axis a = { RectF(r.X + px(56) + k * (w + px(66)), r.Y + px(24), h * 16 / 9, h), -960, 960, 540, -540 };
        axes(g, a, fmt(L"攝影機%s　採用 %d 點", k ? L"二" : L"一", (int)o.t.size()), L"u (像素)", L"v (像素)", true);
        std::vector<V2> q;
        for (int i = 0; i <= 200; i++) q.push_back(o.cam.project(cur->fit.position(cur->p.t * i / 200 + (k ? cur->fit.dt : 0))));
        a.curve(g, q, cBall, 1.5);
        for (const V2& u : o.uv) mark(g, a.X(u[0]), a.Y(u[1]), 2.4, cCam[k], k);
        legend(g, a.r.GetRight() - px(4), a.r.GetBottom() - px(46), { { L"求得球路的投影", cBall, 4 }, { L"影像點", cCam[k], k } });
        double s = cur->fit.sigma, m = std::max(3.2 * s, 1e-3), t1 = 1000 * cur->p.t;
        for (const V2& e : cur->fit.res[k]) m = std::max({ m, 1.1 * std::fabs(e[0]), 1.1 * std::fabs(e[1]) });
        float top = a.r.GetBottom() + px(72);
        Axis b = { RectF(a.r.X, top, w, r.GetBottom() - top - px(42)), -.03 * t1, 1.05 * t1, -m, m };
        axes(g, b, fmt(L"標準誤差 %.3f 像素，虛線為正負 2 倍", s), L"時間 (ms)", L"影像殘差 (像素)");
        for (int q : { -2, 2 }) line(g, b.r.X, b.Y(q * s), b.r.GetRight(), b.Y(q * s), cSub, 1, DashStyleDash);
        for (size_t i = 0; i < o.t.size(); i++) {
            const V2& e = cur->fit.res[k][i]; double x = b.X(1000 * o.t[i]);
            line(g, x, b.Y(0), x, b.Y(e[0]), cCam[k], 1); mark(g, x, b.Y(e[0]), 2.4, cCam[k]); mark(g, x, b.Y(e[1]), 2.6, cText, 2);
        }
        legend(g, b.r.GetRight(), b.r.Y - px(2), { { L"水平", cCam[k], 0 }, { L"垂直", cText, 2 } }, true);
    }
}
void table(Graphics& g, float x, float y, float w, const std::vector<std::vector<Str>>& t, const Vec& right) {
    for (size_t i = 0; i < t.size(); i++, y += px(26)) {
        for (size_t j = 0; j < t[i].size(); j++) text(g, t[i][j], x + (float)(j ? right[j] * w : 0), y + px(12), 13, i ? cText : cSub, j ? 1 : -1);
        fill(g, x, y + px(25), w, std::max(1.0f, std::floor(px(1))), cLine);
    }
}
void summary(Str* c) {
    for (int k = 0; k < 2; k++) { int i = pick(K_CAM1 + k); c[0] += (k ? L"＋" : L"") + (i < 4 ? fmt(L"%d", i + 1) : Str(L"自訂")); }
    c[0] += fmt(L"，%.0f 度", viewAngle(in.cam[0], in.cam[1]));
    c[1] = fmt(L"%.2f", 100 * std::hypot(cur->sx, cur->sz)); c[2] = fmt(L"%.0f", cur->fit.cond()); c[3] = callText(cur->v.call);
}
void drawCompare(Graphics& g, RectF r) {
    float w = (r.Width - px(20)) / 2, x2 = r.X + w + px(20), y = r.Y;
    text(g, L"同一組影像，三種方法的進壘點", r.X, y + px(14), 14, cText);
    text(g, L"兩組設定並列", x2, y + px(14), 14, cText);
    std::vector<std::vector<Str>> a = { { L"方法", L"誤差 x", L"誤差 z", L"距離 cm" } }, b = { { L"", L"機位", L"標準差 cm", L"條件數", L"判定" } };
    const V3 X[3] = { cur->p.X, cur->lin, cur->tri }; const wchar_t* n[3] = { L"本法", L"等加速度模型", L"逐格定位＋二次迴歸" };
    for (int i = 0; i < 3; i++) {
        double e = 100 * (X[i][0] - cur->trueX[0]), f = 100 * (X[i][2] - cur->trueX[2]);
        if (std::isnan(e)) a.push_back({ n[i], L"-", L"-", L"無解" });
        else a.push_back({ n[i], fmt(L"%.2f", e), fmt(L"%.2f", f), fmt(L"%.2f", std::hypot(e, f)) });
    }
    Str c[4]; summary(c);
    b.push_back({ L"目前", c[0], c[1], c[2], c[3] });
    for (int i = 0; i < 2; i++) { const Str* s = saved[i].cell; if (saved[i].on) b.push_back({ i ? L"乙" : L"甲", s[0], s[1], s[2], s[3] }); else b.push_back({ i ? L"乙" : L"甲", L"未儲存", L"-", L"-", L"-" }); }
    table(g, r.X, y + px(34), w, a, { 0, .62, .8, 1 }); table(g, x2, y + px(34), w, b, { 0, .4, .62, .79, 1 });
    text(g, cloud.empty() ? Str(L"重複模擬：每次換一組雜訊") : fmt(L"重複模擬：完成 %d 次", (int)cloud.size()), r.X, y + px(160), 13, cSub);
    text(g, L"參數掃描：預測標準差", x2, y + px(160), 13, cSub);
    float top = y + px(208), h = r.GetBottom() - top - px(68);
    Axis p = { RectF(r.X + px(54), top, w - px(58), h), -1, 1, -1, 1 };
    if (!cloud.empty()) {
        double m = 0;
        for (auto& e : cloud) for (const V2& q : e) if (std::isfinite(q[0])) m = std::max({ m, std::fabs(q[0]), std::fabs(q[1]) });
        m = 1.1 * std::max({ m, 200 * cur->sx, 200 * cur->sz, 1e-3 });
        double sc = std::max(1.0f, p.r.Width / p.r.Height), sy = std::max(1.0f, p.r.Height / p.r.Width);
        p.x0 = -m * sc; p.x1 = m * sc; p.y0 = -m * sy; p.y1 = m * sy;       // 兩軸比例相同
        axes(g, p, L"進壘誤差分布", L"x 誤差 (cm)", L"z 誤差 (cm)");
        const Color col[3] = { cBall, cSub, cCam[1] }; const int kind[3] = { 0, 3, 2 };
        for (int k : { 2, 1, 0 }) for (auto& e : cloud) if (std::isfinite(e[k][0])) mark(g, p.X(e[k][0]), p.Y(e[k][1]), 2.4, col[k], kind[k]);
        std::vector<V2> q;
        for (int i = 0; i <= 72; i++) q.push_back({ 200 * cur->sx * std::cos(i * PI / 36), 200 * cur->sz * std::sin(i * PI / 36) });
        p.curve(g, q, cText, 1.3);
        legend(g, p.r.GetRight(), p.r.Y, { { L"本法", cBall, 0 }, { L"等加速度", cSub, 3 }, { L"逐格定位", cCam[1], 2 }, { L"本法 2 倍標準差", cText, 4 } });
        text(g, fmt(L"均方根誤差　本法 %.2f cm　等加速度 %.2f cm　逐格定位 %.2f cm", rmse[0], rmse[1], rmse[2]), r.X, r.GetBottom() - px(12), 13, cSub);
    } else { frame(g, p.r, cLine); text(g, L"按「模擬 200 次」後顯示三種方法的誤差分布", p.r.X + p.r.Width / 2, p.r.Y + p.r.Height / 2, 13, cSub, 0); }
    if (swX.empty()) return;
    int k = pick(K_SWEEP); double m = 0;
    for (double v : swY) if (std::isfinite(v)) m = std::max(m, v);
    auto tr = [&](double v) { return k == 1 ? std::log2(v / 30) : v; };
    Axis s = { RectF(x2 + px(54), top, w - px(58), h), k == 0 ? 0 : k == 1 ? -.2 : -.1, k == 0 ? 180 : k == 1 ? 4.2 : 5.1, 0, 1.15 * std::max(m, 1e-9) };
    Vec tk = { 0, 1, 2, 3, 4 }; std::vector<Str> tn = { L"30", L"60", L"120", L"240", L"480" };
    axes(g, s, L"", k == 0 ? L"兩機水平夾角 (度)" : k == 1 ? L"每秒張數" : L"影像雜訊 (像素)", L"進壘點標準差 (cm)", false, k == 1 ? &tk : nullptr, k == 1 ? &tn : nullptr);
    std::vector<V2> q;
    for (size_t i = 0; i < swX.size(); i++) q.push_back({ tr(swX[i]), swY[i] });
    s.curve(g, q, cBall, 2.2);
    if (k == 0) {
        mark(g, s.X(bestX), s.Y(bestY), 5, cYes);
        Str t = fmt(L"黃金分割 %.1f 度，%d 次", bestX, bestN);
        legend(g, s.r.GetRight() - px(10), s.r.Y, { { L"預測標準差", cBall, 4 }, { t.c_str(), cYes, 0 } });
    } else if (k == 1) for (const V2& v : q) mark(g, s.X(v[0]), s.Y(v[1]), 3.5, cBall);
    else mark(g, s.X(in.px), s.Y(spread(in.cam[1], in.fps, in.px)), 5, cYes);
}
void drawHelp(Graphics& g, RectF r) {
    float y = r.Y + px(4);
    for (auto& h : HELP) {
        text(g, h[0], r.X, y + px(11.2), 14, cSub);
        y += paragraph(g, h[1], r.X + px(84), y, std::min(r.Width - px(90), px(680)), 14, cText) + px(12);
    }
}

// ---------------------------------------------------------------- 進壘窗、數值列、左側面板
void drawZone(Graphics& g, RectF r) {
    double x = 100 * cur->p.X[0], z = 100 * cur->p.X[2], w = 50 * Y_PLATE, lo = 27 * in.height, hi = 53.5 * in.height, R = 100 * RADIUS;
    double ex = x - R * cur->v.dir[0], ez = z - R * cur->v.dir[1];      // 球面最靠近好球帶的一點
    text(g, L"進壘窗（捕手視角）", r.X, r.Y + px(10), 15, cText);
    float magH = px(160), top = r.Y + px(30), h = r.GetBottom() - px(116) - magH - px(30) - top - px(26), W = r.Width - px(32);
    double y0 = std::min(0.0, z - 6) - 3, y1 = std::max(hi + 12, z + 8), k = std::min(h / (y1 - y0), W / (2 * std::max(45.0, std::fabs(x) + 8)));
    Axis a = { RectF(r.X + px(30), top, W, h), -W / 2 / k, W / 2 / k, y1 - h / k, y1 };
    axes(g, a, L"", L"", L"");
    auto box = [](const Axis& a, double x0, double z1, double w, double h) { return RectF((float)a.X(x0), (float)a.Y(z1), (float)(a.X(x0 + w) - a.X(x0)), (float)(a.Y(z1 - h) - a.Y(z1))); };
    auto ring = [&](const Axis& a, double cx, double cz, Color c, double w, DashStyle d = DashStyleSolid) { Pen p(c, px(w)); p.SetDashStyle(d); g.DrawEllipse(&p, box(a, cx - R, cz + R, 2 * R, 2 * R)); };
    RectF zn = box(a, -w, hi, 2 * w, hi - lo);
    fill(g, zn.X, zn.Y, zn.Width, zn.Height, alpha(cYes, 14)); frame(g, zn, cYes, 2);
    line(g, a.X(-w), a.Y(0), a.X(w), a.Y(0), cSub, 3);
    text(g, fmt(L"%.1f cm", hi), zn.X, zn.Y - px(10), 12, cSub); text(g, fmt(L"%.1f cm", lo), zn.X, zn.GetBottom() + px(11), 12, cSub);
    { SolidBrush b(cBall); g.FillEllipse(&b, box(a, x - R, z + R, 2 * R, 2 * R)); }
    ring(a, 100 * cur->trueX[0], 100 * cur->trueX[2], cText, 1, DashStyleDash);
    for (int i = 0; i < 2; i++) if (saved[i].on) { double u = 100 * saved[i].X[0], v = 100 * saved[i].X[2]; ring(a, u, v, cSub, 1.2); text(g, i ? L"乙" : L"甲", (float)a.X(u), (float)a.Y(v + R) - px(9), 12, cSub, 0); }
    RectF m(r.X, r.GetBottom() - px(116) - magH, r.Width, magH);
    double mh = 8.0 * magH / m.Width;
    frame(g, box(a, ex - 4, ez + mh / 2, 8, mh), cText);
    text(g, L"邊緣放大鏡（寬 8 cm）　白帶為正負 2 倍標準差", r.X, m.Y - px(12), 12, cSub);
    Axis b = { m, ex - 4, ex + 4, ez - mh / 2, ez + mh / 2 };
    g.SetClip(m);
    zn = box(b, -w, hi, 2 * w, hi - lo);
    fill(g, zn.X, zn.Y, zn.Width, zn.Height, alpha(cYes, 26));
    { SolidBrush q(alpha(cBall, 90)); g.FillEllipse(&q, box(b, x - R, z + R, 2 * R, 2 * R)); }
    ring(b, x, z, cBall, 2);
    line(g, zn.X, zn.Y, zn.GetRight(), zn.Y, cYes, 2); line(g, zn.X, zn.GetBottom(), zn.GetRight(), zn.GetBottom(), cYes, 2);
    line(g, zn.X, zn.Y, zn.X, zn.GetBottom(), cYes, 2); line(g, zn.GetRight(), zn.Y, zn.GetRight(), zn.GetBottom(), cYes, 2);
    double s = 200 * cur->v.s, dx = cur->v.dir[0], dz = cur->v.dir[1], nx = -.28 * dz, nz = .28 * dx;
    auto P = [&](double u, double v) { return PointF((float)b.X(u), (float)b.Y(v)); };
    PointF q[4] = { P(ex - s * dx - nx, ez - s * dz - nz), P(ex + s * dx - nx, ez + s * dz - nz), P(ex + s * dx + nx, ez + s * dz + nz), P(ex - s * dx + nx, ez - s * dz + nz) };
    { SolidBrush br(alpha(cText, 215)); g.FillPolygon(&br, q, 4); }
    line(g, b.X(ex - nx), b.Y(ez - nz), b.X(ex + nx), b.Y(ez + nz), cBack, 1);
    g.ResetClip();
    frame(g, m, cLine);
    RectF v(r.X, m.GetBottom() + px(10), px(104), px(46));
    int c = cur->v.call;
    fill(g, v.X, v.Y, v.Width, v.Height, stale ? cSub : c > 0 ? cYes : c < 0 ? cNo : cText);
    text(g, callText(c), v.X + v.Width / 2, v.Y + v.Height / 2, c ? 21 : 18, cBack, 0, true);
    text(g, fmt(L"%s %.2f cm", cur->v.m >= 0 ? L"壓線" : L"離邊緣", 100 * std::fabs(cur->v.m)), r.GetRight(), v.Y + v.Height / 2, 18, stale ? cSub : cText, 1, true);
    text(g, fmt(L"2 倍標準差 %.2f cm", s), r.GetRight(), v.GetBottom() + px(16), 13, cSub, 1);
    text(g, fmt(L"與模擬真值差　x %.2f　z %.2f cm", x - 100 * cur->trueX[0], z - 100 * cur->trueX[2]), r.GetRight(), v.GetBottom() + px(38), 13, cSub, 1);
}
void drawFoot(Graphics& g, RectF r) {
    fill(g, r.X, r.Y, r.Width, r.Height, cPanel);
    const V3& v = cur->p.v;
    const wchar_t* n[] = { L"進壘球速 km/h", L"進壘 x、z cm", L"標準差 x、z cm", L"時間差 ms", L"條件數", L"迭代", L"影像點", L"計算時間 ms" };
    Str s[] = { fmt(L"%.1f", 3.6 * std::sqrt(dot(v, v))), fmt(L"%.2f   %.2f", 100 * cur->p.X[0], 100 * cur->p.X[2]), fmt(L"%.2f   %.2f", 100 * cur->sx, 100 * cur->sz),
                in.sync ? fmt(L"%.2f ± %.2f", 1000 * cur->fit.dt, 1000 * cur->sdt) : L"未求", fmt(L"%.1f", cur->fit.cond()), fmt(L"%d", cur->fit.it), fmt(L"%d", cur->fit.m / 2), fmt(L"%.1f", calcMs) };
    const double w[] = { 10, 13, 13, 12, 8, 6, 7, 9 };
    float x = r.X + px(18);
    for (int i = 0; i < 8; i++) { text(g, n[i], x, r.Y + px(20), 12, cSub); text(g, s[i], x, r.Y + px(48), 20, stale ? cSub : cText); x += (r.Width - px(30)) * (float)w[i] / 78; }
}
void drawLeft(Graphics& g, float h) {
    fill(g, 0, 0, px(LEFT), h, cPanel);
    float y = 0;
    for (const Row& r : rows) {
        y = px(r.y + 12);
        if (r.kind == HEAD) text(g, r.text, px(16), y, 14, r.first < 0 ? cText : cCam[r.first], -1, true);
        if (r.kind == NUMS || r.kind == COMBO) text(g, r.text, px(16), y, 12, cSub);
        if (r.kind == NUMS) for (int i = r.first; i < r.first + r.n; i++) {
            const RectF& b = fd[i].box;
            fill(g, b.X, b.Y, b.Width, b.Height, cInput);
            frame(g, b, fd[i].bad ? cBall : GetFocus() == fd[i].h ? cText : cLine);
        }
    }
    paragraph(g, message, px(16), y + px(24), px(270), 12, alarm ? cBall : cYes);
}
void drawAll(Graphics& g, float w, float h) {
    fill(g, 0, 0, w, h, cBack);
    drawLeft(g, h);
    if (!cur) return;
    RectF mid(px(LEFT + 16), px(48), w - px(LEFT + RIGHT + 30), h - px(FOOT + 56));
    if (page == 0) { mid.Height -= px(40); drawPath(g, mid); }
    if (page == 1) drawImage(g, mid);
    if (page == 2) drawCompare(g, mid);
    if (page == 3) drawHelp(g, mid);
    drawZone(g, RectF(w - px(RIGHT - 8), px(8), px(RIGHT - 24), h - px(FOOT + 10)));
    drawFoot(g, RectF(px(LEFT), h - px(FOOT), w - px(LEFT), px(FOOT)));
}
void quality(Graphics& g) { g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); g.SetPixelOffsetMode(PixelOffsetModeHalf); }
void paint() {
    PAINTSTRUCT ps; HDC dc = BeginPaint(hMain, &ps);
    RECT rc; GetClientRect(hMain, &rc);
    if (rc.right > 0 && rc.bottom > 0) {
        if (!base) { base = std::make_unique<Bitmap>(rc.right, rc.bottom, PixelFormat32bppPARGB); Graphics g(base.get()); quality(g); drawAll(g, (float)rc.right, (float)rc.bottom); }
        Bitmap buf(rc.right, rc.bottom, PixelFormat32bppPARGB);
        Graphics g(&buf), out(dc);
        g.DrawImage(base.get(), 0, 0, rc.right, rc.bottom); quality(g);
        if (cur && page == 0) drawMoving(g);
        out.DrawImage(&buf, 0, 0, rc.right, rc.bottom);
    }
    EndPaint(hMain, &ps);
}

// ---------------------------------------------------------------- 控制項外觀
void buffered(HDC dc, RECT rc, const std::function<void(Graphics&, float, float)>& f) {
    Bitmap b(rc.right - rc.left, rc.bottom - rc.top, PixelFormat32bppPARGB);
    Graphics g(&b), out(dc); quality(g);
    f(g, (float)b.GetWidth(), (float)b.GetHeight());
    out.DrawImage(&b, (int)rc.left, (int)rc.top, (int)b.GetWidth(), (int)b.GetHeight());
}
LRESULT CALLBACK ComboProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc);
        buffered(dc, rc, [&](Graphics& g, float w, float t) {
            fill(g, 0, 0, w, t, cInput); frame(g, RectF(0, 0, w, t), GetFocus() == h ? cText : cLine);
            text(g, windowText(h), px(6), t / 2, 12, cText);
            float x = w - px(13), y = t / 2; SolidBrush b(cSub);
            PointF q[3] = { { x - px(4), y - px(2) }, { x + px(4), y - px(2) }, { x, y + px(3) } }; g.FillPolygon(&b, q, 3);
        });
        EndPaint(h, &ps);
        return 0;
    }
    LRESULT r = DefSubclassProc(h, msg, wp, lp);
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == CB_SETCURSEL || msg == WM_LBUTTONDOWN || msg == WM_MOUSEMOVE || msg == WM_MOUSELEAVE) InvalidateRect(h, nullptr, FALSE);
    return r;
}
void drawItem(const DRAWITEMSTRUCT* d) {
    if (d->CtlType == ODT_COMBOBOX) {
        if (d->itemID == (UINT)-1 || (d->itemState & ODS_COMBOBOXEDIT)) { InvalidateRect(d->hwndItem, nullptr, FALSE); return; }
        wchar_t s[60]; SendMessage(d->hwndItem, CB_GETLBTEXT, d->itemID, (LPARAM)s);
        buffered(d->hDC, d->rcItem, [&](Graphics& g, float w, float h) { fill(g, 0, 0, w, h, d->itemState & ODS_SELECTED ? cLine : cInput); text(g, s, px(6), h / 2, 12, cText); });
        return;
    }
    int id = d->CtlID; bool down = d->itemState & ODS_SELECTED, focus = (d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT), tab = id >= B_TAB, on = tab && id - B_TAB == page;
    Str s = windowText(d->hwndItem);
    buffered(d->hDC, d->rcItem, [&](Graphics& g, float w, float h) {
        if (id == B_SYNC) {
            fill(g, 0, 0, w, h, cPanel);
            RectF b(0, h / 2 - px(7), px(14), px(14));
            fill(g, b.X, b.Y, b.Width, b.Height, cInput); frame(g, b, focus ? cText : cLine);
            if (in.sync) { Pen p(cYes, px(2)); PointF q[3] = { { px(3), h / 2 }, { px(6), h / 2 + px(3.5) }, { px(11), h / 2 - px(4) } }; g.DrawLines(&p, q, 3); }
            text(g, s, px(21), h / 2, 12, cText);
            return;
        }
        bool main = id == B_CALC;
        fill(g, 0, 0, w, h, main ? down ? Color(255, 140, 122) : cBall : down ? cLine : tab && !on ? cBack : cInput);
        if (!main && (!tab || on || focus)) frame(g, RectF(0, 0, w, h), focus || on ? cText : cLine);
        if (main && focus) frame(g, RectF(0, 0, w, h), cText);
        text(g, s, w / 2, h / 2, id <= B_AIM2 ? 12 : 13, main ? cBack : tab && !on ? cSub : cText, 0, main);
    });
}

// ---------------------------------------------------------------- 視窗與控制項
HWND make(const wchar_t* cls, const wchar_t* txt, DWORD style, int id) {
    return CreateWindow(cls, txt, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP | style, 0, 0, 10, 10, hMain, (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
}
void createControls() {
    auto combo = [](int k, const std::vector<Str>& items) {
        hCombo[k] = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL, ID_COMBO + k);
        SetWindowSubclass(hCombo[k], ComboProc, 0, 0);
        for (const Str& s : items) SendMessage(hCombo[k], CB_ADDSTRING, 0, (LPARAM)s.c_str());
        choose(k, 0);
    };
    auto button = [](int id, const wchar_t* s) { hBtn[id - 300] = make(L"BUTTON", s, BS_OWNERDRAW, id); };
    std::vector<Str> kinds; for (const PitchType& p : PITCHES) kinds.push_back(p.name);
    kinds.push_back(L"自訂");
    for (const Row& r : rows) {                             // 依建立順序決定 Tab 鍵的順序
        if (r.kind == NUMS) for (int i = r.first; i < r.first + r.n; i++) fd[i].h = make(L"EDIT", L"", ES_RIGHT | ES_AUTOHSCROLL, ID_EDIT + i);
        if (r.kind == COMBO) combo(r.first, r.first == K_KIND ? kinds : r.first == K_FPS ? std::vector<Str>{ L"30", L"60", L"120", L"240", L"480" } : std::vector<Str>{ L"本壘板中間", L"本壘板前緣" });
        if (r.kind == CAMERA) { combo(K_CAM1 + r.first, { L"論文攝影機 1", L"論文攝影機 2", L"論文攝影機 3", L"論文攝影機 4", L"自訂" }); button(B_AIM1 + r.first, L"對準球路"); }
        if (r.kind == CHECK) button(B_SYNC, L"一起求時間差");
        if (r.kind == BUTTONS) { button(B_CALC, L"計算"); button(B_SEED, L"換雜訊"); button(B_RESET, L"重設"); }
    }
    const wchar_t* tabs[] = { L"球路", L"影像", L"比較", L"說明" };
    for (int i = 0; i < 4; i++) button(B_TAB + i, tabs[i]);
    button(B_PLAY, L"播放"); combo(K_RATE, { L"0.05 倍速", L"0.1 倍速", L"0.25 倍速", L"1 倍速" }); choose(K_RATE, 1);
    button(B_SAVE1, L"存成甲"); button(B_SAVE2, L"存成乙"); button(B_MANY, L"模擬 200 次"); combo(K_SWEEP, { L"兩機夾角", L"每秒張數", L"影像雜訊" });
}
void layout() {
    RECT rc; GetClientRect(hMain, &rc);
    double W = rc.right / S, H = rc.bottom / S, y = 6, full = 0;
    auto put = [](HWND h, double x, double y, double w, double t) { MoveWindow(h, lround(x * S), lround(y * S), lround(w * S), lround(t * S), TRUE); };
    auto combo = [&](int k, double x, double y, double w) { SendMessage(hCombo[k], CB_SETITEMHEIGHT, (WPARAM)-1, lround(16 * S)); SendMessage(hCombo[k], CB_SETITEMHEIGHT, 0, lround(24 * S)); put(hCombo[k], x, y, w, 260); };
    if (fEdit) DeleteObject(fEdit);
    fEdit = CreateFont(-lround(12 * S), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Bahnschrift");
    for (const Row& r : rows) full += r.kind == HEAD ? 27 : 24;
    double pitch = std::min(1.0, (H - 70) / full);          // 視窗較矮時縮小列距
    for (Row& r : rows) {
        if (r.kind == HEAD) y += 3 * pitch;
        if (r.kind == BUTTONS) y += 5;
        r.y = y;
        if (r.kind == NUMS) for (int i = 0; i < r.n; i++) {
            double w = (178.0 - 4 * (r.n - 1)) / r.n, x = 110 + i * (w + 4), h = 24 * pitch - 2;
            Field& f = fd[r.first + i];
            f.box = RectF((float)lround(x * S), (float)lround(y * S), (float)lround(w * S), (float)lround(h * S));
            SendMessage(f.h, WM_SETFONT, (WPARAM)fEdit, FALSE);
            put(f.h, x + 4, y + (h - 14) / 2, w - 8, 14);
        }
        if (r.kind == COMBO) combo(r.first, 110, y, 178);
        if (r.kind == CAMERA) { combo(K_CAM1 + r.first, 16, y, 180); put(hBtn[B_AIM1 - 300 + r.first], 202, y, 86, 22); }
        if (r.kind == CHECK) put(hBtn[B_SYNC - 300], 110, y, 178, 22);
        if (r.kind == BUTTONS) { put(hBtn[B_CALC - 300], 16, y, 118, 30); put(hBtn[B_SEED - 300], 140, y, 76, 30); put(hBtn[B_RESET - 300], 222, y, 66, 30); }
        y += 24 * pitch;
    }
    for (int i = 0; i < 4; i++) put(hBtn[B_TAB - 300 + i], LEFT + 16 + i * 74, 8, 70, 28);
    double x0 = LEFT + 16, x1 = W - RIGHT - 14, yb = H - FOOT - 42, half = (x1 - x0 - 20) / 2, mid = x0 + half;
    put(hBtn[B_PLAY - 300], x0, yb, 70, 28); combo(K_RATE, x1 - 96, yb + 3, 96);
    bar = RectF(px(x0 + 84), px(yb), px(x1 - x0 - 84 - 100 - 172), px(28));
    put(hBtn[B_SAVE1 - 300], x1 - 142, 48, 68, 26); put(hBtn[B_SAVE2 - 300], x1 - 68, 48, 68, 26);
    put(hBtn[B_MANY - 300], mid - 100, 195, 100, 26); combo(K_SWEEP, x1 - 110, 197, 110);
    redraw();
}
void show(int p) {
    page = p;
    if (p == 2 && swX.empty()) sweep();
    auto vis = [](HWND h, bool on) { ShowWindow(h, on ? SW_SHOW : SW_HIDE); };
    vis(hBtn[B_PLAY - 300], p == 0); vis(hCombo[K_RATE], p == 0);
    for (int b : { B_SAVE1, B_SAVE2, B_MANY }) vis(hBtn[b - 300], p == 2);
    vis(hCombo[K_SWEEP], p == 2);
    for (int i = 0; i < 4; i++) InvalidateRect(hBtn[B_TAB - 300 + i], nullptr, FALSE);
    redraw();
}
void setCamera(int k, const Camera& c) {
    const double v[] = { c.C[0], c.C[1], c.C[2], c.yaw, c.pitch, c.f[0], c.f[1] };
    for (int i = 0; i < 7; i++) write(C1 + 7 * k + i, v[i]);
}
void reset() {
    Input q;
    choose(K_KIND, 0); choose(K_CAM1, 0); choose(K_CAM2, 1); choose(K_FPS, 2); choose(K_PLANE, 0);
    const double v[] = { q.kmh, q.cd, q.cs, q.cl, q.x0[0], q.x0[1], q.x0[2], q.target[0], q.target[1] };
    for (int i = 0; i < 9; i++) write(i, v[i]);
    setCamera(0, q.cam[0]); setCamera(1, q.cam[1]);
    write(PX, q.px); write(DT, q.dt); write(MISS, q.miss); write(SEED, (double)q.seed); write(HEIGHT, q.height);
    in.sync = false; saved[0] = saved[1] = Saved();
    InvalidateRect(hBtn[B_SYNC - 300], nullptr, FALSE);
    recalc();
}
void commit(int i) {                                        // 欄位改完後，選單換成對應項目或「自訂」再計算
    if (i <= CL) {
        try {
            int k = 0; double v[4]; for (int j = 0; j < 4; j++) v[j] = value(j);
            while (k < 6 && std::fabs(PITCHES[k].kmh - v[0]) + std::fabs(PITCHES[k].cd - v[1]) + std::fabs(PITCHES[k].cs - v[2]) + std::fabs(PITCHES[k].cl - v[3]) > 1e-9) k++;
            choose(K_KIND, k);
        } catch (const Str&) {}
    }
    if (i >= C1 && i < PX && windowText(fd[i].h) != fd[i].shown) choose(K_CAM1 + (i - C1) / 7, 4);
    recalc();
}
void onCommand(int id, int code) {
    if (id == IDOK) { int i = GetDlgCtrlID(GetFocus()) - ID_EDIT; if (i >= 0 && i < NF) commit(i); return; }
    if (id >= ID_EDIT && id < ID_EDIT + NF) {
        int i = id - ID_EDIT;
        if (code == EN_SETFOCUS) { PostMessage(fd[i].h, EM_SETSEL, 0, -1); redraw(); }
        if (code == EN_KILLFOCUS) { if (!loading && windowText(fd[i].h) != fd[i].used) commit(i); else redraw(); }
        return;
    }
    if (id >= ID_COMBO && id < ID_COMBO + NK) {
        if (code != CBN_SELCHANGE) return;
        int k = id - ID_COMBO, i = pick(k);
        if (k == K_RATE) return;
        if (k == K_SWEEP) { sweep(); redraw(); return; }
        if (k == K_KIND && i < 6) { const PitchType& p = PITCHES[i]; write(KMH, p.kmh); write(CD, p.cd); write(CS, p.cs); write(CL, p.cl); }
        if ((k == K_CAM1 || k == K_CAM2) && i < 4) setCamera(k - K_CAM1, thesisCam(i + 1));
        recalc();
        return;
    }
    if (code != BN_CLICKED) return;
    if (id >= B_TAB) show(id - B_TAB);
    if (id == B_AIM1 || id == B_AIM2) {
        int k = id - B_AIM1, c = C1 + 7 * k;
        try { V2 w = aim({ value(c), value(c + 1), value(c + 2) }, MID_AIR); write(c + 3, w[0]); write(c + 4, w[1]); choose(K_CAM1 + k, 4); recalc(); }
        catch (const Str& s) { say(s + L"。", true); redraw(); }
    }
    if (id == B_SYNC) { in.sync = !in.sync; InvalidateRect(hBtn[B_SYNC - 300], nullptr, FALSE); recalc(); }
    if (id == B_CALC) recalc();
    if (id == B_SEED) { write(SEED, (double)(in.seed % 999999 + 1)); recalc(); }
    if (id == B_RESET) reset();
    if (!cur) return;
    if (id == B_PLAY) {
        if (playing) { stopPlay(); return; }
        if (now >= 1) now = 0;                              // 停下後再按，從停下的位置繼續
        playing = true; t0 = GetTickCount64() - (ULONGLONG)(1000 * now * cur->p.t / RATE[pick(K_RATE)]);
        SetWindowText(hBtn[B_PLAY - 300], L"停止"); SetTimer(hMain, 1, 15, nullptr);
    }
    if (id == B_SAVE1 || id == B_SAVE2) { Saved& s = saved[id - B_SAVE1]; s = Saved(); s.on = true; s.X = cur->p.X; summary(s.cell); redraw(); }
    if (id == B_MANY) { HCURSOR c = SetCursor(LoadCursor(nullptr, IDC_WAIT)); repeatRuns(); SetCursor(c); redraw(); }
}
void moveTime(int x) { now = std::min(std::max((x - bar.X) / (double)bar.Width, 0.0), 1.0); InvalidateRect(hMain, nullptr, FALSE); }

LRESULT CALLBACK MainProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    static bool drag = false;
    int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
    switch (msg) {
    case WM_CREATE: hMain = h; createControls(); layout(); reset(); show(0); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paint(); return 0;
    case WM_SIZE: if (wp != SIZE_MINIMIZED) layout(); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)lp)->ptMinTrackSize = { lround(1180 * S), lround(700 * S) }; return 0;
    case WM_DPICHANGED: {
        S = HIWORD(wp) / 96.0;
        RECT* r = (RECT*)lp;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout();
        return 0;
    }
    case WM_LBUTTONDOWN:
        SetFocus(h);
        if (cur && page == 0 && bar.Contains((float)mx, (float)my)) { stopPlay(); drag = true; SetCapture(h); moveTime(mx); }
        return 0;
    case WM_MOUSEMOVE: if (drag) moveTime(mx); return 0;
    case WM_LBUTTONUP: if (drag) { drag = false; ReleaseCapture(); } return 0;
    case WM_TIMER:
        if (!playing) return 0;
        now = std::min((GetTickCount64() - t0) / 1000.0 * RATE[pick(K_RATE)] / cur->p.t, 1.0);
        if (now >= 1) stopPlay();
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_COMMAND: onCommand(LOWORD(wp), HIWORD(wp)); return 0;
    case WM_DRAWITEM: drawItem((DRAWITEMSTRUCT*)lp); return TRUE;
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: SetTextColor((HDC)wp, cText.ToCOLORREF()); SetBkColor((HDC)wp, cInput.ToCOLORREF()); return (LRESULT)brInput;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int cmd) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&ic);
    GdiplusStartupInput gi; ULONG_PTR token;
    GdiplusStartup(&token, &gi, nullptr);
    ffCjk = new FontFamily(L"Microsoft JhengHei UI"); ffNum = new FontFamily(L"Bahnschrift"); ffBold = new FontFamily(L"Bahnschrift SemiBold");
    if (!ffNum->IsAvailable()) ffNum = ffCjk;               // 舊版 Windows 沒有 Bahnschrift 時改用正黑體
    if (!ffBold->IsAvailable()) ffBold = ffNum;
    brInput = CreateSolidBrush(cInput.ToCOLORREF());
    WNDCLASS wc = {};
    wc.hInstance = inst; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION); wc.lpfnWndProc = MainProc; wc.lpszClassName = L"PitchTrack";
    RegisterClass(&wc);
    S = GetDpiForSystem() / 96.0;
    RECT wa, r = { 0, 0, lround(1440 * S), lround(860 * S) };
    SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForSystem());
    int w = std::min(r.right - r.left, wa.right - wa.left), h = std::min(r.bottom - r.top, wa.bottom - wa.top);
    HWND win = CreateWindow(L"PitchTrack", L"以兩部攝影機重建棒球三維軌跡與進壘點（C++ 版）", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, wa.left + (wa.right - wa.left - w) / 2, wa.top + (wa.bottom - wa.top - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
    BOOL dark = TRUE; COLORREF cap = cBack.ToCOLORREF(), txt = cText.ToCOLORREF();      // 標題列改成深色
    DwmSetWindowAttribute(win, 20, &dark, sizeof dark); DwmSetWindowAttribute(win, 35, &cap, sizeof cap); DwmSetWindowAttribute(win, 36, &txt, sizeof txt);
    ShowWindow(win, cmd);
    MSG m;
    while (GetMessage(&m, nullptr, 0, 0) > 0) {
        if (IsDialogMessage(win, &m)) continue;             // 讓 Tab 鍵可以切換欄位、Enter 送出
        TranslateMessage(&m); DispatchMessage(&m);
    }
    base.reset();
    GdiplusShutdown(token);
    return 0;
}
