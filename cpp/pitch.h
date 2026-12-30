// 棒球軌跡重建：兩部攝影機、一般線性最小平方
// 座標：原點在本壘板尖端，x 向右（捕手視角）、y 指向投手、z 向上；單位 m、s
#pragma once
#include <algorithm>
#include <array>
#include <string>
#include "numeric.h"
typedef std::array<double, 3> V3;
typedef std::array<double, 2> V2;

const double PI = 3.14159265358979323846, G = 9.81, FT = 0.3048;
const double MASS = 0.145, RADIUS = 0.0366, RHO = 1.19;     // 球重、半徑、空氣密度
const double Y_PLATE = 0.4318, Y_MID = Y_PLATE / 2;         // 本壘板寬 17 吋；量測平面在本壘板中間

inline double aeroK(double rho = RHO, double mass = MASS, double radius = RADIUS) { return 0.5 * rho * PI * radius * radius / mass; }
inline double dot(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline V3 cross(const V3& a, const V3& b) { return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
inline V3 sub(const V3& a, const V3& b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }

// 針孔攝影機：位置 C、水平角 yaw（0 度朝投手，向右為正）、俯角 pitch（向下為正）、焦距 fx、fy（像素）
struct Camera {
    V3 C; double yaw, pitch; V2 f; double w = 1920, h = 1080;
    std::array<V3, 3> R;                                    // 影像右、影像下、視線
    Camera(V3 C = { 0, -10, 3 }, double yaw = 0, double pitch = 0, double fx = 1144.084, double fy = 643.547) : C(C), yaw(yaw), pitch(pitch), f{ fx, fy } {
        double a = yaw * PI / 180, b = pitch * PI / 180;
        V3 z = { std::sin(a) * std::cos(b), std::cos(a) * std::cos(b), -std::sin(b) }, x = { std::cos(a), -std::sin(a), 0 };
        R = { x, cross(z, x), z };
    }
    double depth(const V3& X) const { return dot(R[2], sub(X, C)); }
    V2 project(const V3& X) const {
        V3 d = sub(X, C);
        double z = dot(R[2], d);
        return { f[0] * dot(R[0], d) / z, f[1] * dot(R[1], d) / z };
    }
    bool visible(const V2& u) const { return std::fabs(u[0]) <= w / 2 && std::fabs(u[1]) <= h / 2; }
};
inline V2 aim(const V3& C, const V3& T) {                   // 由位置與注視點求水平角與俯角（度）
    V3 d = sub(T, C);
    return { std::atan2(d[0], d[1]) * 180 / PI, std::atan2(-d[2], std::hypot(d[0], d[1])) * 180 / PI };
}

struct View { Camera cam; Vec t; std::vector<V2> uv; };     // 一部攝影機的影像點

inline void directions(const V3& v, double& s, V3& u, V3& side, V3& up) {
    s = std::sqrt(dot(v, v));
    u = { v[0] / s, v[1] / s, v[2] / s };
    double p = std::hypot(u[0], u[1]);
    side = { -u[1] / p, u[0] / p, 0 };
    up = cross(u, side);
}

// 求解結果；position、velocity 由係數與積分項算出
struct Fit {
    bool physics = true;
    double h = 0, dt = 0, rms = 0, sigma = 0;
    int it = 0, m = 0;
    Vec a, s; Mat H, L;
    std::vector<V3> J[3], I[3], V;                          // 三個係數的速度項、位置項；節點速度
    std::vector<std::vector<V2>> res;                       // 影像殘差
    double cond() const { return powerCond(H, L); }
    // 時間 t 的位置寫成 B a + base；節點之間用三次 Hermite 內插（1151202）
    void basis(double t, double B[3][9], V3& base) const {
        int j = std::min(std::max((int)(t / h), 0), (int)I[0].size() - 2);
        double w = t / h - j, h0 = (1 + 2 * w) * (1 - w) * (1 - w), h1 = w * (1 - w) * (1 - w) * h, h2 = w * w * (3 - 2 * w), h3 = w * w * (w - 1) * h;
        for (int k = 0; k < 3; k++)
            for (int i = 0; i < 3; i++) {
                B[i][k] = i == k;
                B[i][3 + k] = i == k ? t : 0;
                B[i][6 + k] = h0 * I[k][j][i] + h1 * J[k][j][i] + h2 * I[k][j + 1][i] + h3 * J[k][j + 1][i];
            }
        base = { 0, 0, physics ? -G * t * t / 2 : 0 };
    }
    V3 position(double t) const {
        double B[3][9]; V3 p;
        basis(t, B, p);
        for (int i = 0; i < 3; i++) for (int k = 0; k < 9; k++) p[i] += B[i][k] * a[k];
        return p;
    }
    V3 velocity(double t) const {                           // 節點之間的速度用線性內插
        double q = std::min(std::max(t / h, 0.0), V.size() - 1.0);
        int j = std::min((int)q, (int)V.size() - 2);
        V3 v;
        for (int i = 0; i < 3; i++) v[i] = V[j][i] + (q - j) * (V[j + 1][i] - V[j][i]);
        return v;
    }
};

// 由影像座標求軌跡。未知數 a = [x0 y0 z0 vx vy vz c1 c2 c3]，c 為阻力、側向、升力係數（等加速度模型時為三軸加速度）
// 投影式乘開後，每個像素座標給一條對 a 為線性的方程式；積分項用前一次的速度，重複到係數不變
// sync = true 時多一個未知數：第二部攝影機的時間差（秒），以泰勒一階展開處理
inline Fit fitPitch(const std::vector<View>& obs, double K, bool physics = true, bool sync = false, int n = 200, double tail = 0.5, double tol = 1e-9, int maxit = 60) {
    Fit r;
    r.physics = physics;
    int nu = 9 + sync;
    double t1 = 0;
    for (auto& o : obs) {
        r.m += 2 * (int)o.t.size();
        if (!o.t.empty()) t1 = std::max(t1, o.t.back());
        for (auto& u : o.uv) if (!std::isfinite(u[0]) || !std::isfinite(u[1])) throw Err("影像座標含有非數值");
    }
    if (r.m < nu + 1) throw Err("影像點太少，至少需要 5 個點");
    double h = r.h = (t1 + tail) / n;
    r.V.assign(n + 1, V3{ 0, -38, 0 });                     // 起始猜測：水平直飛
    std::vector<Vec> depth;
    for (auto& o : obs) depth.push_back(Vec(o.t.size(), 1.0));
    for (r.it = 1; r.it <= maxit; r.it++) {
        std::vector<V3> F[3];
        for (int k = 0; k < 3; k++) { F[k].resize(n + 1); r.J[k].assign(n + 1, V3{}); r.I[k].assign(n + 1, V3{}); }
        for (int j = 0; j <= n; j++) {
            if (physics) {
                double s; V3 u, side, up;
                directions(r.V[j], s, u, side, up);
                for (int i = 0; i < 3; i++) { F[0][j][i] = -K * s * s * u[i]; F[1][j][i] = K * s * s * side[i]; F[2][j][i] = K * s * s * up[i]; }
            } else for (int k = 0; k < 3; k++) {
                F[k][j] = V3{}; r.J[k][j][k] = j * h; r.I[k][j][k] = j * h * j * h / 2;
            }
        }
        if (physics) for (int k = 0; k < 3; k++) for (int j = 1; j <= n; j++) for (int i = 0; i < 3; i++) {
            r.J[k][j][i] = r.J[k][j - 1][i] + h / 2 * (F[k][j - 1][i] + F[k][j][i]);      // 累積梯形法（1151209 第 13-16 頁）
            r.I[k][j][i] = r.I[k][j - 1][i] + h / 2 * (r.J[k][j - 1][i] + r.J[k][j][i]);
        }
        bool free = sync && r.it > 3;                       // 先求出大致球路，再放開時間差
        int nc = 9 + free;
        Mat Z, Q; Vec y; std::vector<V3> b;
        for (size_t c = 0; c < obs.size(); c++) for (size_t q = 0; q < obs[c].t.size(); q++) {
            const Camera& cam = obs[c].cam;
            double t = obs[c].t[q] + (c ? r.dt : 0), B[3][9], d = depth[c][q];
            V3 base, off;
            r.basis(t, B, base);
            Vec row(3 * nc, 0.0);                           // 相機座標 = row a + off
            for (int i = 0; i < 3; i++) {
                for (int k = 0; k < 9; k++) row[i * nc + k] = cam.R[i][0] * B[0][k] + cam.R[i][1] * B[1][k] + cam.R[i][2] * B[2][k];
                if (free && c) row[i * nc + 9] = dot(cam.R[i], r.velocity(t));            // 時間差的係數就是球的速度
                off[i] = dot(cam.R[i], sub(base, cam.C));
            }
            for (int k = 0; k < 2; k++) {                   // 泰勒一階：(f X - u0 Z) / Z0 = u - u0，u0、Z0 為前一次的投影點與深度
                Vec z(nc);
                double w = r.it > 1 ? r.res[c][q][k] : 0, u = obs[c].uv[q][k] - w;
                for (int j = 0; j < nc; j++) z[j] = (cam.f[k] * row[k * nc + j] - u * row[2 * nc + j]) / d;
                Z.push_back(z);
                y.push_back((u * off[2] - cam.f[k] * off[k]) / d + w);
            }
            Q.push_back(row); b.push_back(off);
        }
        Vec old = r.a;
        Lsq sol = lsq(Z, y);
        r.a = sol.a; r.H = sol.H; r.L = sol.L; r.s = sol.s;
        double e = 0; size_t p = 0;
        r.res.assign(obs.size(), {});
        for (size_t c = 0; c < obs.size(); c++) for (size_t q = 0; q < obs[c].t.size(); q++, p++) {
            V3 X = b[p];
            for (int i = 0; i < 3; i++) for (int j = 0; j < nc; j++) X[i] += Q[p][i * nc + j] * r.a[j];
            if (X[2] <= 0.1) throw Err("無法決定球的深度，請確認兩部攝影機位置不同且設定正確");
            depth[c][q] = X[2];
            V2 u;
            for (int k = 0; k < 2; k++) { u[k] = obs[c].uv[q][k] - obs[c].cam.f[k] * X[k] / X[2]; e += u[k] * u[k]; }
            r.res[c].push_back(u);
        }
        for (int j = 0; j <= n; j++) for (int i = 0; i < 3; i++)
            r.V[j][i] = r.a[3 + i] + r.a[6] * r.J[0][j][i] + r.a[7] * r.J[1][j][i] + r.a[8] * r.J[2][j][i] - (physics && i == 2 ? G * j * h : 0);
        if (free) {
            r.dt += r.a[9];
            if (std::fabs(r.dt) > 0.1) throw Err("時間差求解發散，請先把兩段影片對齊到一格以內");
        }
        r.a.resize(9);
        r.rms = std::sqrt(e / r.m);
        r.sigma = std::sqrt(e / (r.m - nu));                // 估計標準誤差（1151028 第 24 頁）
        double diff = 1;
        if (r.it > (sync ? 4 : 1)) { diff = 0; for (int k = 0; k < 9; k++) diff = std::max(diff, std::fabs(r.a[k] - old[k]) / std::max(1.0, std::fabs(r.a[k]))); }
        if (diff < tol) return r;
    }
    throw Err("迭代未收斂");
}

struct Cross { double t; V3 X, v; };
inline Cross plate(const Fit& r, double y = Y_MID) {        // 割線法求通過平面 y 的時間、位置、速度
    double g = (r.a[1] - y) / -r.a[4], t = secantRoot([&](double s) { return r.position(s)[1] - y; }, g, 1.05 * g);
    if (!(t > 0 && t <= r.h * (r.V.size() - 1) * (1 + 1e-12))) throw Err("球沒有通過本壘板");
    return { t, r.position(t), r.velocity(t) };
}
// 通過點在 (x, z) 方向 w 的標準差：共變異 = 標準誤差^2 (Z^T Z)^-1，通過點固定在平面 y 上
inline double plateDev(const Fit& r, V2 w, double y = Y_MID) {
    Cross p = plate(r, y);
    double B[3][9]; V3 base;
    r.basis(p.t, B, base);
    Vec g(r.s.size(), 0.0);
    for (int k = 0; k < 9; k++) g[k] = (w[0] * (B[0][k] - p.v[0] / p.v[1] * B[1][k]) + w[1] * (B[2][k] - p.v[2] / p.v[1] * B[1][k])) / r.s[k];
    Vec x = cholSolve(r.L, g);
    double q = 0;
    for (size_t k = 0; k < g.size(); k++) q += g[k] * x[k];
    return r.sigma * std::sqrt(q);
}

// 時間差的標準差（s）；沒有求時間差時為 0
inline double timeDev(const Fit& r) {
    if (r.s.size() < 10) return 0;
    Vec g(10, 0.0); g[9] = 1 / r.s[9];
    return r.sigma * std::sqrt(g[9] * cholSolve(r.L, g)[9]);
}

// 壓線量 m = 球半徑 - 球心到好球帶的距離（在帶內為負）；dir 是最近邊的方向
// 好球帶寬 17 吋，下緣、上緣為身高的 27% 與 53.5%（大聯盟 2026 年電子好球帶）
inline double margin(double x, double z, double height, V2& dir) {
    double lo = 0.27 * height, hi = 0.535 * height, dx = std::fabs(x) - Y_PLATE / 2, dz = std::max(lo - z, z - hi), d;
    double sx = x > 0 ? 1 : -1, sz = z - hi > lo - z ? 1 : -1;
    if (dx > 0 && dz > 0) { d = std::hypot(dx, dz); dir = { sx * dx / d, sz * dz / d }; }
    else if (dx > dz) { d = dx; dir = { sx, 0 }; }
    else { d = dz; dir = { 0, sz }; }
    return RADIUS - d;
}
struct Verdict { double m, s; int call; V2 dir; };          // call：1 好球、-1 壞球、0 誤差內無法分辨
inline Verdict judge(const Fit& r, double height, double y = Y_MID) {
    Cross p = plate(r, y);
    Verdict v;
    v.m = margin(p.X[0], p.X[2], height, v.dir);
    v.s = plateDev(r, v.dir, y);
    v.call = v.m > 2 * v.s ? 1 : v.m < -2 * v.s ? -1 : 0;
    return v;
}

// 比較用：兩機都拍到的時刻逐格三角定位（兩張影像四式、三個未知數），再對三軸各做多項式迴歸
inline Cross fitTriangulate(const std::vector<View>& obs, int deg = 2, double yp = Y_MID, std::vector<V3>* pts = nullptr) {
    Vec t; std::array<Vec, 3> P;
    for (size_t i = 0; i < obs[0].t.size(); i++) for (size_t j = 0; j < obs[1].t.size(); j++) {
        if (std::fabs(obs[0].t[i] - obs[1].t[j]) >= 1e-9) continue;
        Mat Z; Vec y;
        for (int c = 0; c < 2; c++) for (int k = 0; k < 2; k++) {
            const Camera& cam = obs[c].cam;
            double u = obs[c].uv[c ? j : i][k];
            V3 z;
            for (int q = 0; q < 3; q++) z[q] = cam.f[k] * cam.R[k][q] - u * cam.R[2][q];
            Z.push_back({ z[0], z[1], z[2] });
            y.push_back(dot(z, cam.C));
        }
        Vec p = lsq(Z, y).a;
        t.push_back(obs[0].t[i]);
        for (int q = 0; q < 3; q++) P[q].push_back(p[q]);
        if (pts) pts->push_back({ p[0], p[1], p[2] });
    }
    if ((int)t.size() < deg + 2) throw Err("兩機同時拍到的影像太少");
    Vec c[3];
    for (int q = 0; q < 3; q++) c[q] = polyreg(t, P[q], deg);
    auto f = [&](int q, double s) { double v = 0; for (int k = deg; k >= 0; k--) v = v * s + c[q][k]; return v; };
    double s = secantRoot([&](double s) { return f(1, s) - yp; }, t.back(), 1.02 * t.back());
    return { s, { f(0, s), f(1, s), f(2, s) }, {} };
}
