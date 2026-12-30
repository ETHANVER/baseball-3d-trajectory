# 場景：球種、攝影機、影像條件 → 真值球路與兩部攝影機的影像座標
# 攝影機與雜訊設定取自陳佳柔（2026）第 4.2 節；球種取自 MLB Statcast 三天公開數值的右投平均
import math
import numpy as np
from pitch import *
from numeric import golden_min
from simulate import rk4, spin_acc, sample, cross_plate

FT = 0.3048
FOCAL = (1144.084, 643.547)
# 論文外參矩陣換算：位置（英尺）、水平角、俯角
THESIS_CAM = {1: ((8, -10, 10), -20, 20), 2: ((-8, -10, 10), 20, 20), 3: ((8, 65, 9), 200, 20), 4: ((-27.4716, -1.0380, 11.8972), 45, 20)}
MID_AIR = (0, 8.5, 1.2)                            # 球路中點，移動攝影機時的注視點
RELEASE = (-0.60, 16.45, 1.75)                     # 出手點，右投平均值取整
# 球種：球速 km/h、阻力係數、側向係數、升力係數（Statcast 右投平均值取整）
PITCHES = {"四縫線直球": (152.7, .34, -.10, .17), "伸卡球": (150.7, .33, -.17, .06), "滑球": (139.1, .31, .05, .01),
           "橫掃球": (133.7, .32, .16, -.01), "曲球": (128.5, .32, .12, -.12), "變速球": (138.6, .32, -.16, .03)}


def thesis_cam(k):
    C, yaw, p = THESIS_CAM[k]
    return Camera(np.array(C) * FT, yaw, p, *FOCAL)


class Rng:
    # 最小標準乘同餘亂數與 Box-Muller 常態轉換；四種語言都用同一寫法，種子相同就得到相同影像雜訊
    def __init__(self, seed):
        self.s = int(seed) % 2147483646 + 1

    def uniform(self):
        self.s = self.s * 16807 % 2147483647
        return self.s / 2147483647

    def normal(self):
        a, b = self.uniform(), self.uniform()
        return math.sqrt(-2 * math.log(a)) * math.cos(2 * math.pi * b)


def spin_axis(v, cs, cl):
    # 轉軸方向：使出手瞬間的馬格努斯力等於指定的側向與升力分量
    _, u, side, up = directions(np.asarray(v, float))
    return np.cross(u, cs * side + cl * up)


def make_acc(v0, c, K):
    cd, cs, cl = c
    m = math.hypot(cs, cl)
    return spin_acc(cd, m, spin_axis(v0, cs, cl) if m else (1, 0, 0), K)


def truth(v0, x0, c, K, h=4e-3):
    n = int(math.ceil((x0[1] + 1.5) / (0.75 * abs(v0[1])) / h))
    return rk4(make_acc(v0, c, K), x0, v0, h, n)


def aim_pitch(kmh, c, x0, target, K, y=Y_MID, h=4e-3):
    # 修正初速方向，使球通過量測平面上的目標點；回傳初速與真值球路
    x0 = np.array(x0, float)
    d = np.array([target[0] - x0[0], y - x0[1], target[1] - x0[2] + 0.8])
    for _ in range(15):
        v0 = d / math.sqrt(d @ d) * kmh / 3.6
        X, V = truth(v0, x0, c, K, h)
        t, p = cross_plate(X, V, h, y)
        ex, ez = target[0] - p[0], target[1] - p[2]
        if abs(ex) + abs(ez) < 1e-10:
            break
        d = d / d[1] * (y - x0[1])
        d[0] += ex
        d[2] += ez
    return v0, X, V


def observe(X, V, h, cams, fps, px=0.0, dt=0.0, miss=0.0, rng=None, dynamic=False):
    # 從出手到球通過本壘板尖端（y=0）的影像座標；第二部攝影機的時鐘差 dt 秒
    t_end, out = cross_plate(X, V, h, 0.0)[0], []
    for k, cam in enumerate(cams):
        t = np.arange(int(t_end * fps) + 1) / fps
        s = t + (dt if k else 0)
        ok = (s >= 0) & (s <= t_end)
        t, s = t[ok], s[ok]
        P = sample(X, V, h, s)
        uv = cam.project(P)
        ok = cam.visible(uv) & (cam.depth(P) > 0.1)
        if rng:
            sd = np.full(len(t), float(px))
            if dynamic:                              # 論文 N4：球徑的 8%，至少 0.5 像素
                sd = np.maximum(0.5, 0.08 * 2 * RADIUS * cam.f[1] / cam.depth(P))
            for i in range(len(t)):
                if miss and rng.uniform() < miss:
                    ok[i] = False
                a, b = rng.normal(), rng.normal()
                uv[i] += [a * sd[i], b * sd[i]]
        out.append((cam, t[ok], uv[ok]))
    return out


# 一次計算的所有輸入；四種語言的介面與核對程式都用同一組欄位與順序
FIELDS = ("kmh cd cs cl x0 y0 z0 tx tz c1x c1y c1z yaw1 pitch1 fx1 fy1 c2x c2y c2z yaw2 pitch2 fx2 fy2 "
          "fps px dt miss seed sync height yp").split()


def defaults():
    p = dict(zip(FIELDS, [*PITCHES["四縫線直球"], *RELEASE, .245, .72] + [0] * 14 + [120, 1, 0, 0, 1, 0, 1.8, Y_MID]))
    for k in (1, 2):
        set_cam(p, k, thesis_cam(k))
    return p


def set_cam(p, k, cam):
    for n, v in zip(("c%dx", "c%dy", "c%dz", "yaw%d", "pitch%d", "fx%d", "fy%d"), [*cam.C, cam.yaw, cam.pitch, *cam.f]):
        p[n % k] = float(v)


def get_cam(p, k):
    return Camera([p["c%dx" % k], p["c%dy" % k], p["c%dz" % k]], p["yaw%d" % k], p["pitch%d" % k], p["fx%d" % k], p["fy%d" % k])


class Case:
    pass


def run_case(p):
    # 模擬影像 → 求解 → 進壘點、標準差、判定與兩種對照方法
    K, r = aero_k(), Case()
    r.cams = [get_cam(p, 1), get_cam(p, 2)]
    v0, r.X, r.V = aim_pitch(p["kmh"], (p["cd"], p["cs"], p["cl"]), (p["x0"], p["y0"], p["z0"]), (p["tx"], p["tz"]), K, p["yp"])
    r.h = 4e-3
    r.true_t, r.true = cross_plate(r.X, r.V, r.h, p["yp"])
    r.obs = observe(r.X, r.V, r.h, r.cams, p["fps"], p["px"], p["dt"] / 1000, p["miss"] / 100, Rng(p["seed"]))
    r.fit = fit(r.obs, K, sync=bool(p["sync"]))
    r.t, r.p, r.v = plate(r.fit, p["yp"])
    r.sd, r.dt_sd = plate_dev(r.fit, y=p["yp"]), time_dev(r.fit)
    r.m, r.s, r.call = judge(r.fit, p["height"], p["yp"])
    r.const = attempt(lambda: plate(fit(r.obs, K, model="const"), p["yp"])[1])
    r.tri = attempt(lambda: fit_triangulate(r.obs, 2, p["yp"])[1])
    return r


def attempt(f):
    # 對照方法解不出來時不影響主要結果
    try:
        return f()
    except ValueError:
        return np.full(3, np.nan)


def case_vector(r):
    # 核對用的數值，依固定順序排列
    f = r.fit
    return [*f.a, f.dt, r.t, r.p[0], r.p[2], *r.v, f.rms, f.sigma, f.cond, f.it, *r.sd, r.m, r.s, {"好球": 1, "壞球": -1}.get(r.call, 0),
            r.const[0], r.const[2], r.tri[0], r.tri[2], r.true[0], r.true[2], f.m // 2, r.dt_sd]


def view_angle(a, b):
    # 從球路中點看兩部攝影機的水平夾角（度）
    f = lambda c: math.atan2(c.C[1] - MID_AIR[1], c.C[0] - MID_AIR[0])
    d = math.degrees(abs(f(a) - f(b)))
    return 360 - d if d > 180 else d


def swing(c1, c2, deg):
    # 第二部攝影機繞球路中點移動，與第一部夾 deg 度，並對準球路中點；用於比較機位
    a = math.atan2(c1.C[1] - MID_AIR[1], c1.C[0] - MID_AIR[0]) + math.radians(deg)
    d = math.hypot(c2.C[0] - MID_AIR[0], c2.C[1] - MID_AIR[1])
    C = [MID_AIR[0] + d * math.cos(a), MID_AIR[1] + d * math.sin(a), c2.C[2]]
    return Camera(C, *aim(C, MID_AIR), *c2.f, c2.size)


def spread(p, r, **over):
    # 給定機位、張數與雜訊大小，預測進壘點標準差（水平與垂直合成，cm）；用無雜訊影像求解，再由誤差傳遞算出
    q = {**dict(cams=r.cams, fps=p["fps"], px=p["px"]), **over}
    try:
        f = fit(observe(r.X, r.V, r.h, q["cams"], q["fps"], 0, 0, 0, Rng(1)), aero_k())
        f.sigma = q["px"]
        return 100 * math.hypot(*plate_dev(f, y=p["yp"]))
    except ValueError:
        return math.nan


def best_angle(p, r, grid=(6, *range(10, 171, 10), 175)):
    # 先掃描找出最小點所在區間，再用黃金分割；回傳掃描結果、最佳夾角、標準差、次數
    f = lambda d: spread(p, r, cams=[r.cams[0], swing(*r.cams, d)])
    y = [f(d) for d in grid]
    i = int(np.nanargmin(y))
    b, v, k = golden_min(f, grid[max(i - 1, 0)], grid[min(i + 1, len(grid) - 1)], 0.05)
    return grid, y, *((b, v) if v <= y[i] else (grid[i], y[i])), k
