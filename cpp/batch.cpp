// 批次驗證與統計：以論文的攝影機、雜訊、張數與遺失率，對 2000 筆實際投球參數計算誤差
// 用法：batch.exe <投球樣本.csv> <輸出資料夾>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <sstream>
#include <thread>
#include <utility>
#include <windows.h>
#include "scene.h"

const double K = aeroK();
struct Sample { int type; V3 x, v, c; Truth T; V3 P; };     // P 是真值通過點
std::vector<Sample> S;
std::wstring outDir;

// ---------------------------------------------------------------- 輸出與平行
struct Table {
    std::string name, s = "[";
    explicit Table(const char* n) : name(n) {}
    void row(std::initializer_list<std::pair<const char*, double>> v, const std::string& label = "") {
        s += s.size() > 1 ? ",\n{" : "\n{";
        bool first = true;
        if (!label.empty()) { s += "\"name\":\"" + label + "\""; first = false; }
        for (auto& p : v) { char b[64]; if (std::isfinite(p.second)) sprintf(b, "%.10g", p.second); else strcpy(b, "null"); s += std::string(first ? "\"" : ",\"") + p.first + "\":" + b; first = false; }
        s += "}";
        printf("%s %s", name.c_str(), label.c_str());
        for (auto& p : v) printf(" %s=%.4g", p.first, p.second);
        printf("\n"); fflush(stdout);
    }
    ~Table() { std::ofstream(std::filesystem::path(outDir) / std::filesystem::u8path(name + ".json")) << s << "\n]\n"; }
};
template <class F> void parallel(int n, F f) {
    std::atomic<int> next{ 0 };
    std::vector<std::thread> w;
    for (int k = 0; k < 5; k++) w.emplace_back([&] { for (int i; (i = next++) < n;) f(i); });
    for (auto& t : w) t.join();
}

// ---------------------------------------------------------------- 一個條件下的誤差統計
struct Cond {
    std::vector<Camera> cams = { thesisCam(1), thesisCam(2) };
    double fps = 120, px = 0, dt = 0, miss = 0; bool dynamic = false, sync = false, physics = true; int tri = 0;
    std::vector<Camera> used;                                                       // 求解時以為的攝影機（檢查校正誤差）
    std::function<void(std::vector<View>&)> edit;                                   // 改動影像點（遮擋、只取前段）
    double KFit = K; Air air; int n = 200; bool path = true;
};
struct One { bool ok = false; double ex, ez, sx, sz, tot = 0, tot2 = 0, dt, sdt = 0, cond, vel, seg[3] = {}; int cnt = 0, segn[3] = {}, it = 0, pts = 0; V3 p; double m, s; int call; };
One solve(const Sample& q, const Cond& c, long long seed, double height = 1.8) {
    One r; Rng g(seed);
    bool other = c.air.slope != 0 || dot(c.air.wind, c.air.wind) > 0;
    Truth T = other ? throwBall(q.v, q.x, q.c, K, 4e-3, c.air) : q.T;
    double tp = T.cross(Y_MID); V3 P = T.at(tp);
    auto o = observe(T, c.cams, c.fps, c.px, c.dt, c.miss, &g, c.dynamic);
    if (c.edit) c.edit(o);
    if (!c.used.empty()) for (size_t k = 0; k < o.size(); k++) o[k].cam = c.used[k];
    try {
        for (auto& v : o) r.pts += (int)v.t.size();
        if (c.tri) { Cross z = fitTriangulate(o, c.tri); r.p = z.X; r.ex = z.X[0] - P[0]; r.ez = z.X[2] - P[2]; r.sx = r.sz = r.dt = 0; r.ok = true; return r; }
        Fit f = fitPitch(o, c.KFit, c.physics, c.sync, c.n);
        Cross z = plate(f);
        r.p = z.X; r.ex = z.X[0] - P[0]; r.ez = z.X[2] - P[2];
        r.sx = plateDev(f, { 1, 0 }); r.sz = plateDev(f, { 0, 1 }); r.dt = f.dt; r.sdt = timeDev(f); r.it = f.it;
        Verdict v = judge(f, height); r.m = v.m; r.s = v.s; r.call = v.call;
        V3 v0 = q.v, w = sub(f.velocity(0), v0);
        r.vel = std::sqrt(dot(f.velocity(0), f.velocity(0))) - std::sqrt(dot(v0, v0)); (void)w;
        if (c.path) for (int i = 0; i / 240.0 < T.cross(0); i++) {                 // 整條球路，固定每秒 240 點比較
            double t = i / 240.0; V3 X = T.at(t), d = sub(f.position(t), X);
            double e = std::sqrt(dot(d, d)), run = q.x[1] - X[1]; int k = run < 6 ? 0 : run < 12 ? 1 : 2;
            r.tot += e; r.tot2 += e * e; r.cnt++; r.seg[k] += e; r.segn[k]++;
        }
        r.ok = true;
    } catch (Err&) {}
    return r;
}
struct Stat { int n = 0, fail = 0; double maex = 0, maez = 0, rx = 0, rz = 0, bx = 0, bz = 0, sx = 0, sz = 0, mae = 0, rmse = 0, max = 0, cov = 0, dt = 0, ddt = 0, vel = 0, dist = 0, seg[3] = {}, pts = 0; int it = 0; std::vector<One> all; };
Stat run(const Cond& c, int n, long long base, const std::vector<Sample>& src = S) {
    Stat s; s.all.resize(n);
    parallel(n, [&](int i) { s.all[i] = solve(src[i % src.size()], c, base * 1000003 + i); });
    double cnt = 0, sn[3] = {};
    for (auto& r : s.all) {
        if (!r.ok) { s.fail++; continue; }
        s.n++;
        s.maex += std::fabs(r.ex); s.maez += std::fabs(r.ez); s.rx += r.ex * r.ex; s.rz += r.ez * r.ez; s.bx += r.ex; s.bz += r.ez;
        s.sx += r.sx * r.sx; s.sz += r.sz * r.sz; s.max = std::max(s.max, std::max(std::fabs(r.ex), std::fabs(r.ez))); s.dist += std::hypot(r.ex, r.ez);
        s.cov += (std::fabs(r.ex) < 2 * r.sx) + (std::fabs(r.ez) < 2 * r.sz); s.dt += r.dt; s.ddt += r.dt * r.dt; s.vel += r.vel * r.vel;
        s.mae += r.tot; s.rmse += r.tot2; cnt += r.cnt; s.it = std::max(s.it, r.it); s.pts += r.pts;
        for (int k = 0; k < 3; k++) { s.seg[k] += r.seg[k]; sn[k] += r.segn[k]; }
    }
    double m = std::max(1, s.n);
    for (double* v : { &s.maex, &s.maez, &s.bx, &s.bz, &s.dist }) *v *= 100 / m;    // 長度一律輸出 cm
    for (double* v : { &s.rx, &s.rz, &s.sx, &s.sz }) *v = 100 * std::sqrt(*v / m);
    s.max *= 100; s.cov /= 2 * m; s.dt *= 1000 / m; s.ddt = 1000 * std::sqrt(s.ddt / m); s.vel = 3.6 * std::sqrt(s.vel / m); s.pts /= m;
    if (cnt) { s.mae *= 100 / cnt; s.rmse = 100 * std::sqrt(s.rmse / cnt); for (int k = 0; k < 3; k++) s.seg[k] *= 100 / std::max(1.0, sn[k]); }
    return s;
}
#define STAT(s) { "n", s.n }, { "fail", s.fail }, { "MAEx", s.maex }, { "MAEz", s.maez }, { "RMSEx", s.rx }, { "RMSEz", s.rz }, { "biasx", s.bx }, { "biasz", s.bz }, { "sdx", s.sx }, { "sdz", s.sz }, \
    { "dist", s.dist }, { "max", s.max }, { "pathMAE", s.mae }, { "pathRMSE", s.rmse }, { "seg1", s.seg[0] }, { "seg2", s.seg[1] }, { "seg3", s.seg[2] }, { "cover", s.cov }, { "speed", s.vel }, { "it", s.it }, { "pts", s.pts }

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(65001);
    if (argc < 3) { printf("用法：batch.exe <投球樣本.csv> <輸出資料夾> [組別]\n"); return 1; }
    outDir = argv[2];
    std::string only; if (argc > 3) { char b[64]; WideCharToMultiByte(CP_ACP, 0, argv[3], -1, b, 64, 0, 0); only = b; }
    std::ifstream f(argv[1]); std::string line; std::getline(f, line);
    int skip = 0;
    while (std::getline(f, line)) {
        std::replace(line.begin(), line.end(), ',', ' '); std::istringstream q(line); Sample s;
        q >> s.type; for (V3* v : { &s.x, &s.v, &s.c }) for (double& z : *v) q >> z;
        try { s.T = throwBall(s.v, s.x, s.c, K); s.P = s.T.at(s.T.cross(Y_MID)); s.T.cross(0); S.push_back(s); } catch (Err&) { skip++; }
    }
    int N = (int)S.size();
    printf("樣本 %d 筆，略過 %d 筆\n", N, skip);
    auto on = [&](char g) { return only.empty() || only.find(g) != std::string::npos; };
    auto t0 = std::chrono::steady_clock::now();
    const double NOISE[] = { 0, .5, 1, 2 };

    if (on('A')) {                                           // 論文表 4.10、4.12：雜訊 × 每秒張數
        Table t("雜訊與張數"); long long id = 1000;
        for (double fps : { 60., 120., 240. }) for (int k = 0; k < 5; k++, id++) {
            Cond c; c.fps = fps; c.px = k < 4 ? NOISE[k] : 0; c.dynamic = k == 4;
            Stat s = run(c, N, id); t.row({ { "fps", fps }, { "level", k }, STAT(s) });
        }
    }
    if (on('B')) {                                           // 論文表 4.11：遺失率（平均遺失率取自表 4.4），雜訊 0.5 像素
        Table t("遺失影像"); long long id = 1100;
        for (double fps : { 60., 120., 240. }) for (double miss : { 0., .024, .235, .086, .341, .6 }) {
            Cond c; c.fps = fps; c.px = .5; c.miss = miss; Stat s = run(c, N, id++); t.row({ { "fps", fps }, { "miss", miss }, STAT(s) });
        }
        Table g("連續遺失"); id = 1150;                       // 最後一段或中段連續拍不到（打者、捕手遮擋）
        for (int where = 0; where < 2; where++) for (double ms : { 0., 50., 100., 150., 200. }) {
            Cond c; c.px = .5;
            c.edit = [=](std::vector<View>& o) { for (auto& v : o) { double e = v.t.back(), a = where ? e - ms / 1000 : (e - ms / 1000) / 2; View w{ v.cam, {}, {} };
                for (size_t i = 0; i < v.t.size(); i++) if (v.t[i] < a || v.t[i] > a + ms / 1000 || ms == 0) { w.t.push_back(v.t[i]); w.uv.push_back(v.uv[i]); } v = w; } };
            Stat s = run(c, N, id++); g.row({ { "end", where }, { "ms", ms }, STAT(s) });
        }
    }
    if (on('C')) {                                           // 六種兩機組合
        Table t("兩機組合"); long long id = 1200;
        for (int a = 1; a < 5; a++) for (int d = a + 1; d < 5; d++) for (double px : { .5, 1. }) {
            Cond c; c.cams = { thesisCam(a), thesisCam(d) }; c.px = px; Stat s = run(c, N, id++);
            Fit r = fitPitch(observe(S[0].T, c.cams, 120, 0), K);
            t.row({ { "a", a }, { "b", d }, { "px", px }, { "angle", viewAngle(c.cams[0], c.cams[1]) }, { "cond", r.cond() }, STAT(s) });
        }
    }
    if (on('D')) {                                           // 方法比較：同一組影像點
        Table t("方法比較"); const char* NAME[] = { "本法", "等加速度", "三角定位＋二次", "三角定位＋三次" };
        for (double px : NOISE) for (int k = 0; k < 4; k++) {
            Cond c; c.px = px; c.physics = k == 0; c.tri = k < 2 ? 0 : k; Stat s = run(c, N, 1300 + (int)(px * 10));
            t.row({ { "method", k }, { "px", px }, STAT(s) }, NAME[k]);
            if (px == 0) for (int ty = 0; ty < 6; ty++) { double e = 0; int m = 0; for (int i = 0; i < N; i++) if (S[i].type == ty && s.all[i].ok) { e += std::hypot(s.all[i].ex, s.all[i].ez); m++; }
                t.row({ { "method", k }, { "type", ty }, { "n", m }, { "dist", 100 * e / m } }, NAME[k]); }
        }
    }
    if (on('E')) {                                           // 好壞球判定（打者身高 1.80 m）
        Table t("判定"); std::vector<double> px = { 0, .5, 1, 2 };
        for (double p : px) {
            Cond c; c.px = p; c.path = false; Stat s = run(c, N, 1400 + (int)(p * 10));
            int M[2][2] = {}, U[2] = {}, W[2] = {}, near_ = 0;
            for (int i = 0; i < N; i++) { V2 d; double m = margin(S[i].P[0], S[i].P[2], 1.8, d); int real = m > 0; auto& r = s.all[i]; if (!r.ok) continue;
                M[real][r.m > 0]++; if (r.call == 0) U[real]++; else if ((r.call > 0) != (real > 0)) W[real]++; near_ += std::fabs(m) < 0.01; }
            t.row({ { "px", p }, { "TN", M[0][0] }, { "FP", M[0][1] }, { "FN", M[1][0] }, { "TP", M[1][1] }, { "unsureBall", U[0] }, { "unsureStrike", U[1] }, { "wrongBall", W[0] }, { "wrongStrike", W[1] }, { "within1cm", near_ } });
        }
    }
    if (on('F')) {                                           // 只看前段就預測進壘點
        Table t("前段預測"); long long id = 1500;
        for (int k = 0; k < 2; k++) for (double fr : { .3, .4, .5, .6, .7, .8, .9, 1. }) {
            Cond c; c.px = .5; c.fps = 240; c.physics = k == 0; c.path = false;
            c.edit = [=](std::vector<View>& o) { for (auto& v : o) { double e = v.t.back() * fr; while (!v.t.empty() && v.t.back() > e + 1e-9) { v.t.pop_back(); v.uv.pop_back(); } } };
            Stat s = run(c, N, id + (int)(fr * 10)); t.row({ { "physics", !k }, { "part", fr }, STAT(s) });
        }
    }
    if (on('G')) {                                           // 視線夾角：第二部攝影機繞球路中點移動
        Table t("夾角"); Camera c1 = thesisCam(1), c2 = thesisCam(2); long long id = 1600;
        auto sd = [&](double deg) { double q = 0; for (int i = 0; i < 12; i++) { auto o = observe(S[i].T, { c1, swing(c1, c2, deg) }, 120, 0); Fit f = fitPitch(o, K); f.sigma = 1; double a = plateDev(f, { 1, 0 }), d = plateDev(f, { 0, 1 }); q += a * a + d * d; } return 100 * std::sqrt(q / 12); };
        for (double deg : { 5., 10., 20., 30., 45., 60., 75., 90., 105., 120., 135., 150., 165., 175. }) {
            Cond c; c.cams = { c1, swing(c1, c2, deg) }; c.px = 1; c.path = false; Stat s = run(c, 600, id++);
            t.row({ { "deg", deg }, { "theory", sd(deg) }, STAT(s) });
        }
        double g = goldenMin(sd, 20, 160, 0.01), best = 0, bv = 1e9; for (double d = 20; d <= 160; d += 0.5) { double v = sd(d); if (v < bv) { bv = v; best = d; } }
        t.row({ { "golden", g }, { "value", sd(g) }, { "scan", best }, { "scanValue", bv } }, "最佳夾角");
    }
    if (on('H')) {                                           // 兩機時間差：不處理與一起求
        Table t("時間差"); long long id = 1700;
        for (double ms : { 0., .5, 1., 2., 4., 8. }) for (int sync = 0; sync < 2; sync++) {
            Cond c; c.px = .5; c.dt = ms / 1000; c.sync = sync; Stat s = run(c, N, id++); double v = 0; for (auto& r : s.all) if (r.ok) { double d = 1000 * r.dt - (sync ? ms : 0); v += d * d; }
            t.row({ { "ms", ms }, { "sync", sync }, { "dtMean", s.dt }, { "dtRMSE", std::sqrt(v / s.n) }, STAT(s) });
        }
    }
    if (on('L')) {                                           // 各機位能不能決定時間差（時間差 4 ms）
        Table t("時間差與機位"); long long id = 2100;
        for (int a = 1; a <= 4; a++) for (int b = a + 1; b <= 4; b++) for (double px : { .5, 2. }) {
            Cond c; c.cams = { thesisCam(a), thesisCam(b) }; c.px = px; c.dt = .004; c.sync = true; Stat s = run(c, N, id++); double v = 0, w = 0; for (auto& r : s.all) if (r.ok) { double d = 1000 * r.dt - 4; v += d * d; w += 1e6 * r.sdt * r.sdt; }
            t.row({ { "a", (double)a }, { "b", (double)b }, { "px", px }, { "angle", viewAngle(thesisCam(a), thesisCam(b)) }, { "dtMean", s.dt }, { "dtRMSE", std::sqrt(v / s.n) }, { "dtSd", std::sqrt(w / s.n) }, STAT(s) });
        }
    }
    if (on('I')) {                                           // 校正與模型誤差（不加像素雜訊，只看偏差）
        Table t("設定誤差"); const Camera A = thesisCam(1), B = thesisCam(2);
        auto one = [&](const char* name, double amount, Camera a, Camera d, double kf, Air air, double fit = 0) { Cond c; c.used = { a, d }; c.KFit = K * kf; c.air = air; Stat s = run(c, 500, 1); t.row({ { "amount", amount }, STAT(s) }, name); };
        for (double cm : { 1., 2., 5. }) for (int ax = 0; ax < 3; ax++) { V3 C = A.C; C[ax] += cm / 100; const char* n[] = { "攝影機一位置 x", "攝影機一位置 y", "攝影機一位置 z" }; one(n[ax], cm, Camera(C, A.yaw, A.pitch), B, 1, {}); }
        for (double d : { .02, .05, .1 }) { one("攝影機一水平角", d, Camera(A.C, A.yaw + d, A.pitch), B, 1, {}); one("攝影機一俯角", d, Camera(A.C, A.yaw, A.pitch + d), B, 1, {}); }
        for (double p : { .1, .5, 1. }) one("攝影機一焦距", p, Camera(A.C, A.yaw, A.pitch, A.f[0] * (1 + p / 100), A.f[1] * (1 + p / 100)), B, 1, {});
        one("空氣密度", 10, A, B, 1.1, {}); one("空氣密度", -10, A, B, .9, {});
        for (double w : { 3., 6. }) { one("側風", w, A, B, 1, { { w, 0, 0 }, 0 }); one("逆風", w, A, B, 1, { { 0, w, 0 }, 0 }); }
        one("阻力係數隨速率變化", .01, A, B, 1, { {}, -.01 });
        one("轉軸固定假設", 0, A, B, 1, {});
    }
    if (on('J')) {                                           // 梯形法格數與收斂階數
        Table t("格數收斂"); std::vector<View> o; std::vector<std::vector<View>> all; for (int i = 0; i < 60; i++) all.push_back(observe(S[i].T, { thesisCam(1), thesisCam(2) }, 120, 0));
        std::vector<Cross> ref; for (auto& v : all) ref.push_back(plate(fitPitch(v, K, true, false, 6400)));
        for (int n : { 10, 20, 40, 80, 160, 320, 640 }) { double e = 0, a = 0; for (size_t i = 0; i < all.size(); i++) { Fit r = fitPitch(all[i], K, true, false, n); Cross p = plate(r); e = std::max(e, std::hypot(p.X[0] - ref[i].X[0], p.X[2] - ref[i].X[2])); }
            // 積分本身：固定係數，由出手積分到本壘板，與細格結果比較
            for (int i = 0; i < 20; i++) { auto go = [&](int m) { Fit r = fitPitch(all[i], K, true, false, 6400); double h = 0.4 / m; V3 I{}, J{}; auto F = [&](double t) { double s; V3 u, sd, up; directions(r.velocity(t), s, u, sd, up); V3 q; for (int k = 0; k < 3; k++) q[k] = K * s * s * (-r.a[6] * u[k] + r.a[7] * sd[k] + r.a[8] * up[k]); return q; };
                    V3 f0 = F(0); for (int j = 1; j <= m; j++) { V3 f1 = F(j * h); for (int k = 0; k < 3; k++) { double J1 = J[k] + h / 2 * (f0[k] + f1[k]); I[k] += h / 2 * (J[k] + J1); J[k] = J1; } f0 = f1; } return I; };
                V3 d = sub(go(n), go(5120)); a = std::max(a, std::sqrt(dot(d, d))); }
            t.row({ { "cells", n }, { "plate", 100 * e }, { "integral", 100 * a } }); }
    }
    if (on('K')) {                                           // 一部與兩部攝影機：在正確解處組出方程式，比較條件數與每像素標準差
        Table t("一部與兩部"); const Sample& q = S[0]; Fit r = fitPitch(observe(q.T, { thesisCam(1), thesisCam(2) }, 120, 0), K);
        const char* NAME[] = { "攝影機 1", "攝影機 2", "攝影機 3", "攝影機 4", "攝影機 1＋2" };
        for (int k = 0; k < 5; k++) {
            std::vector<Camera> cs; if (k < 4) cs = { thesisCam(k + 1) }; else cs = { thesisCam(1), thesisCam(2) };
            Mat Z; Vec y; for (auto& o : observe(q.T, cs, 120, 0)) for (size_t i = 0; i < o.t.size(); i++) { double B[3][9]; V3 base; r.basis(o.t[i], B, base); double d = o.cam.depth(r.position(o.t[i]));
                for (int a = 0; a < 2; a++) { Vec z(9); for (int j = 0; j < 9; j++) for (int c = 0; c < 3; c++) z[j] += (o.cam.f[a] * o.cam.R[a][c] - o.uv[i][a] * o.cam.R[2][c]) * B[c][j] / d; Z.push_back(z); y.push_back(0); } }
            Lsq l = lsq(Z, y); Fit g = r; g.H = l.H; g.L = l.L; g.s = l.s; g.sigma = 1; bool ok = true; try { fitPitch(observe(q.T, cs, 120, 0), K); } catch (Err&) { ok = false; }
            t.row({ { "cond", g.cond() }, { "sdx", 100 * plateDev(g, { 1, 0 }) }, { "sdz", 100 * plateDev(g, { 0, 1 }) }, { "converged", ok } }, NAME[k]);
        }
    }
    printf("共 %.1f 秒\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
}
