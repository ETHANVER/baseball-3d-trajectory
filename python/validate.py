# 數值方法與模型的驗證：和解析解、手算例、numpy 與 scipy 內建函式比較，並測試異常輸入
# 用法：python validate.py（約一分鐘），結果寫到 結果/驗證_Python.json
import json
import math
import os
import numpy as np
from scipy import integrate, optimize
from numeric import *
from pitch import *
from pitch import aero_terms
from scene import *
from scene import make_acc
from simulate import rk4

K, OUT = aero_k(), []


def check(name, value, limit, unit="", theory=None, got=None):
    ok = bool(value <= limit)
    OUT.append(dict(name=name, value=float(value), limit=float(limit), unit=unit, ok=ok, theory=theory, got=got))
    print(("通過　" if ok else "不通過") + f" {name}：{value:.3g} {unit}（上限 {limit:g}）")


def methods():
    # 講義例題與內建函式
    a = polyreg(np.arange(6.0), np.array([2.1, 7.7, 13.6, 27.2, 40.9, 61.1]), 2)
    check("多項式迴歸：講義 1151028 第 30 頁例題，係數最大差", max(abs(a - [2.4786, 2.3593, 1.8607])), 5e-5)
    g = np.random.default_rng(5)
    dL = dx = dc = 0
    for _ in range(50):
        Z, b = g.normal(size=(30, 9)) * 10**g.uniform(-2, 2, 9), g.normal(size=30)
        x, H, L, s = lsq(Z, b)
        ref = np.linalg.lstsq(Z, b, rcond=None)[0]
        dL = max(dL, abs(L - np.linalg.cholesky(H)).max())
        dx = max(dx, abs(x - ref).max() / abs(ref).max())
        dc = max(dc, abs(power_cond(H, L) / np.linalg.cond(Z / s) - 1))
    check("丘列斯基分解與 numpy 的最大差", dL, 1e-13)
    check("最小平方解與 numpy 的最大相對差", dx, 1e-10)
    check("冪方法求條件數與 numpy 的最大相對差", dc, 1e-6)
    e = [abs(cumtrap(np.sin(np.linspace(0, 2, n + 1))[:, None], 2 / n)[-1, 0] - (1 - math.cos(2))) for n in (20, 40, 80)]
    check("梯形法收斂階數與理論值 2 的差", abs(math.log2(e[1] / e[2]) - 2), 0.01, theory=2.0, got=math.log2(e[1] / e[2]))
    f = lambda q: math.exp(-q) - q
    check("割線法解 exp(-x) = x，與 scipy 的差", abs(secant_root(f, 0, 1)[0] - optimize.brentq(f, 0, 1, xtol=1e-15)), 1e-12)
    f = lambda q: (q - 2)**4 + q
    check("黃金分割求極小，與 scipy 的差", abs(golden_min(f, 0, 3, 1e-8)[0] - optimize.minimize_scalar(f, bounds=(0, 3), method="bounded", options=dict(xatol=1e-10)).x), 1e-5)


def vec(f):
    # 模擬程式的加速度以串列傳遞，這裡轉成陣列計算
    return lambda v: list(f(np.array(v)))


def truth_model():
    # 產生模擬影像的程式：每項都有解析解可以比
    x0, v0 = np.array([0., 17, 2]), np.array([1., -40, 1])
    X, _ = rk4(make_acc(v0, (0, 0, 0), K), x0, v0, 4e-3, 100)
    th = x0 + v0 * .4 + [0, 0, -G * .08]
    check("無空氣力：0.4 s 後的位置與拋體公式", abs(X[-1] - th).max(), 1e-12, "m", th[2], X[-1][2])
    vt = math.sqrt(G / (K * .35))
    X, V = rk4(vec(lambda v: -.35 * K * math.sqrt(v @ v) * v + [0, 0, -G]), np.zeros(3), np.zeros(3), 4e-3, 750)
    th = vt * math.tanh(G * 3 / vt)
    check("垂直落下 3 s 的速率與 tanh 解析解（講義 1150923 高空彈跳者）", abs(-V[-1, 2] - th), 1e-6, "m/s", th, -V[-1, 2])
    th = vt**2 / G * math.log(math.cosh(G * 3 / vt))
    check("垂直落下 3 s 的距離與解析解", abs(-X[-1, 2] - th), 1e-6, "m", th, -X[-1, 2])
    # 只有阻力（不計重力）的水平飛行：v = v0/(1+kv0t)
    k = K * .35
    drag = vec(lambda v: -k * math.sqrt(v @ v) * v)
    X, V = rk4(drag, np.zeros(3), np.array([0., -42, 0]), 4e-3, 100)
    th = math.log(1 + k * 42 * .4) / k
    check("只有阻力：0.4 s 的飛行距離與解析解", abs(-X[-1, 1] - th), 1e-9, "m", th, -X[-1, 1])
    # 只有馬格努斯力、轉軸垂直：等速圓周運動，半徑 R = 1/(K C)
    c = .2
    turn = vec(lambda v: K * c * math.sqrt(v @ v) * np.cross([0, 0, 1.], v))
    X, V = rk4(turn, np.zeros(3), np.array([0., -42, 0]), 4e-3, 100)
    R, w = 1 / (K * c), K * c * 42
    th = R * (1 - math.cos(w * .4))
    check("只有側向力：0.4 s 的側向位移與圓周運動解析解", abs(abs(X[-1, 0]) - th), 1e-9, "m", th, abs(X[-1, 0]))
    # 和 scipy 高精度積分比較
    T = aim_pitch(152.7, (.34, -.10, .17), RELEASE, (.245, .72), K, Y_MID)
    ac = make_acc(T[0], (.34, -.10, .17), K)
    s = integrate.solve_ivp(lambda t, q: np.concatenate([q[3:], ac(q[3:])]), (0, .4), np.concatenate([T[1][0], T[2][0]]), rtol=1e-12, atol=1e-12)
    check("四縫線直球 0.4 s 的位置與 scipy 積分的差", 100 * abs(T[1][100] - s.y[:3, -1]).max(), 1e-6, "cm")
    # 攝影機
    cam = Camera([0, -10, 2], 0, 0, 1000, 1000)
    check("投影手算例：右 1 m、上 1 m、距離 10 m 應為 (100, -100)", abs(cam.project([[1, 0, 3]]) - [[100, -100]]).max(), 1e-10, "px")
    P = np.random.default_rng(1).uniform([-1, 0, 0], [1, 17, 2.5], (40, 3))
    two = [thesis_cam(1), thesis_cam(2)]
    check("三角定位還原無雜訊點的最大差", abs(triangulate(two, [q.project(P) for q in two]) - P).max(), 1e-9, "m")


def solver():
    # 求解程式：兩份各自寫的加速度公式、無雜訊還原、與 scipy 非線性最小平方比較
    W = np.random.default_rng(1).uniform([-5, -45, -8], [5, -25, 5], (50, 3))
    c = (.33, -.1, .2)
    A = sum(q * T for q, T in zip(c, aero_terms(W, K))) + [0, 0, -G]
    check("模擬與求解兩份加速度公式在出手瞬間的最大差", max(abs(A[i] - make_acc(W[i], c, K)(W[i])).max() for i in range(50)), 1e-11, "m/s2")
    worst = cw = 0
    for name in PITCHES:
        for pair in ((1, 2), (1, 4), (3, 4)):
            for fps in (30, 60, 120, 240, 480):
                p = defaults()
                p.update(zip(("kmh", "cd", "cs", "cl"), PITCHES[name]), px=0, fps=fps)
                set_cam(p, 1, thesis_cam(pair[0])), set_cam(p, 2, thesis_cam(pair[1]))
                v0, X, V = aim_pitch(p["kmh"], [p[k] for k in ("cd", "cs", "cl")], RELEASE, (.245, .72), K, Y_MID)
                f = fit(observe(X, V, 4e-3, [get_cam(p, 1), get_cam(p, 2)], fps, 0, 0, 0, Rng(1)), K)
                worst = max(worst, 100 * np.linalg.norm(plate(f)[1][[0, 2]] - [.245, .72]))
                cw = max(cw, abs(f.a[6] - p["cd"]))
    check("無雜訊還原：6 球種、3 種機位、每秒 30 到 480 張，進壘點最大誤差", worst, 0.05, "cm")
    check("同上，阻力係數最大誤差", cw, 0.02)
    # 獨立解法：直接對出手位置、速度、係數做非線性最小平方，預測用 RK4 積分（轉軸固定），不經過本專題的線性化
    p = defaults()
    r = run_case(p)

    def resid(a):
        X, V = rk4(make_acc(a[3:6], a[6:9], K), a[:3], a[3:6], 4e-3, 130)
        out = []
        for cam, t, uv in r.obs:
            out.append((uv - cam.project(sample(X, V, 4e-3, t))).ravel())
        return np.concatenate(out)
    s = optimize.least_squares(resid, r.fit.a, x_scale=np.maximum(.1, abs(r.fit.a)), xtol=1e-12, ftol=1e-14)
    X, V = rk4(make_acc(s.x[3:6], s.x[6:9], K), s.x[:3], s.x[3:6], 4e-3, 130)
    q = cross_plate(X, V, 4e-3, Y_MID)[1]
    d = 100 * abs(q - r.p)[[0, 2]].max()
    check("同一組含雜訊影像，進壘點與 scipy 非線性最小平方的差", d, 0.02, "cm")
    # 判定的手算例
    for x, z, want in ((0, .7245, RADIUS + Y_PLATE / 2), (Y_PLATE / 2 + .02, .8, RADIUS - .02), (Y_PLATE / 2 + .03, .27 * 1.8 - .04, RADIUS - .05), (0, .535 * 1.8 + .01, RADIUS - .01)):
        got = margin_at(x, z, 1.8)
        check(f"壓線量手算例 (x, z) = ({100 * x:.2f}, {100 * z:.1f}) cm", 100 * abs(got - want), 1e-10, "cm", 100 * want, 100 * got)


def bad_inputs():
    # 每一種異常輸入都要得到說明原因的錯誤，不可以給出數字
    r = run_case(defaults())
    o, t = r.obs, r.obs[0][1]
    cases = {"兩部攝影機在同一位置": [o[0], o[0]], "只有一部攝影機": [o[0]], "各只有 2 個影像點": [(c, a[:2], b[:2]) for c, a, b in o],
             "所有時間相同": [(c, 0 * a + .1, b) for c, a, b in o], "影像座標含非數值": [(o[0][0], t, o[0][2] * np.nan), o[1]],
             "兩部攝影機資料對調": [(o[1][0], *o[0][1:]), (o[0][0], *o[1][1:])]}
    rows = []
    for k, q in cases.items():
        try:
            f = fit(q, K)
            rows.append((k, f"沒有報錯，殘差 {f.rms:.0f} 像素"))
        except ValueError as e:
            rows.append((k, str(e)))
        print("異常輸入", rows[-1])
    return rows


if __name__ == "__main__":
    methods()
    truth_model()
    solver()
    bad = bad_inputs()
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "結果", "驗證_Python.json")
    json.dump(dict(checks=OUT, bad=bad), open(path, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    print(len(OUT), "項，不通過", sum(not q["ok"] for q in OUT))
