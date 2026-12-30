// 場景：球種、攝影機、影像條件 → 真值球路與兩部攝影機的影像座標
// 攝影機與雜訊設定取自陳佳柔（2026）第 4.2 節；球種取自 MLB Statcast 三天公開數值的右投平均
// 四階 Runge-Kutta 只用來產生已知真值的模擬球路，不是求解方法
#pragma once
#include "pitch.h"

struct PitchType { const wchar_t* name; double kmh, cd, cs, cl; };
const PitchType PITCHES[] = { { L"四縫線直球", 152.7, .34, -.10, .17 }, { L"伸卡球", 150.7, .33, -.17, .06 }, { L"滑球", 139.1, .31, .05, .01 },
                              { L"橫掃球", 133.7, .32, .16, -.01 }, { L"曲球", 128.5, .32, .12, -.12 }, { L"變速球", 138.6, .32, -.16, .03 } };
const V3 RELEASE = { -0.60, 16.45, 1.75 }, MID_AIR = { 0, 8.5, 1.2 };       // 出手點（右投平均取整）；球路中點

inline Camera thesisCam(int k) {                            // 論文外參矩陣換算：位置（英尺）、水平角、俯角
    static const double C[4][5] = { { 8, -10, 10, -20, 20 }, { -8, -10, 10, 20, 20 }, { 8, 65, 9, 200, 20 }, { -27.4716, -1.0380, 11.8972, 45, 20 } };
    const double* c = C[k - 1];
    return Camera({ c[0] * FT, c[1] * FT, c[2] * FT }, c[3], c[4]);
}

// 最小標準乘同餘亂數與 Box-Muller 常態轉換；四種語言都用同一寫法，種子相同就得到相同影像雜訊
struct Rng {
    long long s;
    explicit Rng(long long seed) : s(seed % 2147483646 + 1) {}
    double uniform() { s = s * 16807 % 2147483647; return s / 2147483647.0; }
    double normal() { double a = uniform(), b = uniform(); return std::sqrt(-2 * std::log(a)) * std::cos(2 * PI * b); }
};

struct Truth {                                              // 模擬球路：節點位置與速度
    double h; std::vector<V3> X, V;
    V3 at(double t) const {                                 // 三次 Hermite 內插
        int j = std::min(std::max((int)(t / h), 0), (int)X.size() - 2);
        double s = t / h - j; V3 p;
        for (int i = 0; i < 3; i++) p[i] = (1 + 2 * s) * (1 - s) * (1 - s) * X[j][i] + s * (1 - s) * (1 - s) * h * V[j][i]
                                         + s * s * (3 - 2 * s) * X[j + 1][i] + s * s * (s - 1) * h * V[j + 1][i];
        return p;
    }
    double cross(double y) const {                          // 二分法求通過平面 y 的時間
        size_t j = 0;
        while (j < X.size() && X[j][1] > y) j++;
        if (j == 0 || j == X.size()) throw Err("球沒有通過本壘板，請調整球速或目標");
        double lo = (j - 1) * h, hi = j * h;
        for (int k = 0; k < 60; k++) { double mid = (lo + hi) / 2; (at(mid)[1] > y ? lo : hi) = mid; }
        return hi;
    }
};

struct Air { V3 wind{}; double slope = 0; };                // 只用於檢查模型誤差：風速、阻力係數隨速率的變化

inline Truth throwBall(const V3& v0, const V3& x0, const V3& c, double K, double h = 4e-3, const Air& air = {}) {
    double m = std::hypot(c[1], c[2]), sp; V3 u, side, up, ax = { 1, 0, 0 };
    directions(v0, sp, u, side, up);
    if (m) {                                                // 轉軸固定在空間中，出手瞬間的馬格努斯力等於指定的側向與升力分量
        ax = cross(u, V3{ c[1] * side[0] + c[2] * up[0], c[1] * side[1] + c[2] * up[1], c[1] * side[2] + c[2] * up[2] });
        double q = std::sqrt(dot(ax, ax));
        for (double& z : ax) z /= q;
    }
    auto acc = [&](const V3& vel) {
        V3 v = sub(vel, air.wind), w = cross(ax, v), a;
        double s = std::sqrt(dot(v, v)), cd = c[0] + air.slope * (s - sp);
        for (int i = 0; i < 3; i++) a[i] = K * s * (-cd * v[i] + m * w[i]);
        a[2] -= G;
        return a;
    };
    int n = (int)std::ceil((x0[1] + 1.5) / (0.75 * std::fabs(v0[1])) / h);
    Truth r{ h, { x0 }, { v0 } };
    V3 x = x0, v = v0;
    auto go = [&](double q, const V3& k) { return V3{ v[0] + q * k[0], v[1] + q * k[1], v[2] + q * k[2] }; };
    for (int j = 0; j < n; j++) {
        V3 k1 = acc(v), k2 = acc(go(h / 2, k1)), k3 = acc(go(h / 2, k2)), k4 = acc(go(h, k3));
        for (int i = 0; i < 3; i++) {
            x[i] += h * v[i] + h * h / 6 * (k1[i] + k2[i] + k3[i]);
            v[i] += h / 6 * (k1[i] + 2 * k2[i] + 2 * k3[i] + k4[i]);
        }
        r.X.push_back(x); r.V.push_back(v);
    }
    return r;
}

// 修正初速方向，使球通過量測平面上的目標點
inline Truth aimPitch(double kmh, const V3& c, const V3& x0, const V2& target, double K, double y = Y_MID) {
    V3 d = { target[0] - x0[0], y - x0[1], target[1] - x0[2] + 0.8 };
    Truth r;
    for (int k = 0; k < 15; k++) {
        double q = kmh / 3.6 / std::sqrt(dot(d, d));
        r = throwBall({ d[0] * q, d[1] * q, d[2] * q }, x0, c, K);
        V3 p = r.at(r.cross(y));
        double ex = target[0] - p[0], ez = target[1] - p[2], g = (y - x0[1]) / d[1];
        if (std::fabs(ex) + std::fabs(ez) < 1e-10) break;
        d = { d[0] * g + ex, d[1] * g, d[2] * g + ez };
    }
    return r;
}

// 從出手到球通過本壘板尖端（y = 0）的影像座標；第二部攝影機的時鐘差 dt 秒；dynamic 為論文 N4 雜訊（球徑 8%，至少 0.5 像素）
inline std::vector<View> observe(const Truth& r, const std::vector<Camera>& cams, double fps, double px, double dt = 0, double miss = 0, Rng* rng = nullptr, bool dynamic = false) {
    double end = r.cross(0);
    std::vector<View> out;
    for (size_t k = 0; k < cams.size(); k++) {
        View o{ cams[k], {}, {} };
        for (int i = 0; i <= (int)(end * fps); i++) {
            double t = i / fps, s = t + (k ? dt : 0);
            if (s < 0 || s > end) continue;
            V3 X = r.at(s);
            V2 u = cams[k].project(X);
            double z = cams[k].depth(X);
            bool ok = cams[k].visible(u) && z > 0.1;
            if (rng) {
                double sd = dynamic ? std::max(0.5, 0.08 * 2 * RADIUS * cams[k].f[1] / z) : px;
                if (miss > 0 && rng->uniform() < miss) ok = false;
                u[0] += sd * rng->normal();
                u[1] += sd * rng->normal();
            }
            if (ok) { o.t.push_back(t); o.uv.push_back(u); }
        }
        out.push_back(o);
    }
    return out;
}

// 把第二部攝影機移到與第一部夾 deg 度的位置（同距離、同高度，對準球路中點）
inline Camera swing(const Camera& c1, const Camera& c2, double deg) {
    double a = std::atan2(c1.C[1] - MID_AIR[1], c1.C[0] - MID_AIR[0]) + deg * PI / 180, d = std::hypot(c2.C[0] - MID_AIR[0], c2.C[1] - MID_AIR[1]);
    V3 C = { MID_AIR[0] + d * std::cos(a), MID_AIR[1] + d * std::sin(a), c2.C[2] };
    V2 w = aim(C, MID_AIR);
    return Camera(C, w[0], w[1], c2.f[0], c2.f[1]);
}
inline double viewAngle(const Camera& c1, const Camera& c2) {   // 從球路中點看兩部攝影機的水平夾角
    double a = std::atan2(c1.C[1] - MID_AIR[1], c1.C[0] - MID_AIR[0]) - std::atan2(c2.C[1] - MID_AIR[1], c2.C[0] - MID_AIR[0]);
    a = std::fabs(std::remainder(a, 2 * PI)) * 180 / PI;
    return a;
}

// ---------------------------------------------------------------- 一次計算
// 所有輸入；四種語言的介面與核對程式都用同一組欄位與順序
struct Input {
    double kmh = 152.7, cd = .34, cs = -.10, cl = .17; V3 x0 = RELEASE; V2 target = { .245, .72 };
    Camera cam[2] = { thesisCam(1), thesisCam(2) };
    double fps = 120, px = 1, dt = 0, miss = 0; long long seed = 1; bool sync = false; double height = 1.8, yp = Y_MID;
};
struct Case { Truth truth; double trueT; V3 trueX; std::vector<View> obs; Fit fit; Cross p; double sx, sz, sdt; Verdict v; V3 lin, tri; };

// 模擬影像 → 求解 → 進壘點、標準差、判定與兩種對照方法
inline Case runCase(const Input& q) {
    const V3 none = { NAN, NAN, NAN };
    double K = aeroK();
    Case r;
    r.truth = aimPitch(q.kmh, { q.cd, q.cs, q.cl }, q.x0, q.target, K, q.yp);
    r.trueT = r.truth.cross(q.yp);
    r.trueX = r.truth.at(r.trueT);
    Rng g(q.seed);
    r.obs = observe(r.truth, { q.cam[0], q.cam[1] }, q.fps, q.px, q.dt / 1000, q.miss / 100, &g);
    r.fit = fitPitch(r.obs, K, true, q.sync);
    r.p = plate(r.fit, q.yp);
    r.sx = plateDev(r.fit, { 1, 0 }, q.yp); r.sz = plateDev(r.fit, { 0, 1 }, q.yp);
    r.sdt = timeDev(r.fit);
    r.v = judge(r.fit, q.height, q.yp);
    try { r.lin = plate(fitPitch(r.obs, K, false), q.yp).X; } catch (Err&) { r.lin = none; }     // 對照方法解不出來時不影響主要結果
    try { r.tri = fitTriangulate(r.obs, 2, q.yp).X; } catch (Err&) { r.tri = none; }
    return r;
}
