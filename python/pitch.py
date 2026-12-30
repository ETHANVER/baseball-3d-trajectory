# 棒球軌跡重建：兩部攝影機、一般線性最小平方
# 座標：原點在本壘板尖端，x 向右（捕手視角）、y 指向投手、z 向上；單位 m、s
import math
import numpy as np
from numeric import lsq, chol_solve, power_cond, cumtrap, secant_root, polyreg

G = 9.81
MASS, RADIUS, RHO = 0.145, 0.0366, 1.19    # 球重、半徑、空氣密度
Y_PLATE = 0.4318                           # 本壘板寬與前後長，17 吋
Y_MID = Y_PLATE / 2                        # 本壘板中間，論文與大聯盟電子好球帶的量測平面


def aero_k(rho=RHO, mass=MASS, radius=RADIUS):
    return 0.5 * rho * math.pi * radius**2 / mass      # 氣動加速度 = K * 係數 * 速率平方


class Camera:
    # 針孔攝影機：位置 C、水平角 yaw（0 度朝投手，向右為正）、俯角 pitch（向下為正）、焦距 fx、fy（像素）
    # 影像座標以畫面中心為原點，向右、向下為正
    def __init__(self, C, yaw, pitch, fx=1144.084, fy=643.547, size=(1920, 1080)):
        self.C, self.yaw, self.pitch, self.f, self.size = np.array(C, float), yaw, pitch, (fx, fy), size
        a, b = math.radians(yaw), math.radians(pitch)
        z = np.array([math.sin(a) * math.cos(b), math.cos(a) * math.cos(b), -math.sin(b)])
        x = np.array([math.cos(a), -math.sin(a), 0])
        self.R = np.array([x, np.cross(z, x), z])      # 列向量：影像右、影像下、視線

    def project(self, X):
        q = (np.atleast_2d(X) - self.C) @ self.R.T
        return q[:, :2] / q[:, 2:] * self.f

    def depth(self, X):
        return (np.atleast_2d(X) - self.C) @ self.R[2]

    def visible(self, uv):
        return (abs(uv[:, 0]) <= self.size[0] / 2) & (abs(uv[:, 1]) <= self.size[1] / 2)


def aim(C, T):
    # 由位置與注視點求水平角與俯角（度）
    d = np.array(T, float) - np.array(C, float)
    return math.degrees(math.atan2(d[0], d[1])), math.degrees(math.atan2(-d[2], math.hypot(d[0], d[1])))


def directions(v):
    # 速率、飛行方向、水平側向、垂直於兩者的方向（向上為正）
    s = np.sqrt((v * v).sum(-1, keepdims=True))
    u = v / s
    side = np.stack([-u[..., 1], u[..., 0], 0 * u[..., 0]], -1)
    side /= np.sqrt((side * side).sum(-1, keepdims=True))
    return s, u, side, np.cross(u, side)


def aero_terms(v, K):
    # 三個係數（阻力、側向、升力）各自對應的加速度，每項大小為 K * 速率平方
    s, u, side, up = directions(v)
    w = K * s * s
    return -w * u, w * side, w * up


class Fit:
    # 求解結果
    @property
    def cond(self):
        return power_cond(self.H, self.L)


def fit(obs, K, model="physics", sync=False, n=200, tail=0.5, tol=1e-9, maxit=60):
    """由影像座標求軌跡。obs = [(攝影機, 時間陣列, 影像座標陣列), ...]
    未知數 a = [x0 y0 z0 vx vy vz c1 c2 c3]，c 為阻力、側向、升力係數（等加速度模型時為三軸加速度）
    位置 r(t) = r0 + v0 t - g t^2/2 + c1 I1(t) + c2 I2(t) + c3 I3(t)，I 由前一次的速度以梯形法積分兩次得到
    投影式 u = f X / Z 在前一次的球路附近取泰勒一階（1150930 第 19-21 頁），得到對 a 為線性的式子 (f X - u0 Z) / Z0 = u - u0
    u0、Z0 是前一次的投影點與深度，第一次沒有前一次的球路，用量測值 u 與 1 代替；每次只解一個線性最小平方
    sync=True 時多一個未知數：第二部攝影機的時間差（秒），以泰勒一階展開處理"""
    m, nu = 2 * sum(len(t) for _, t, _ in obs), 9 + bool(sync)
    if m < nu + 1:
        raise ValueError("影像點太少，至少需要 5 個點")
    if any(not np.all(np.isfinite(uv)) for _, _, uv in obs):
        raise ValueError("影像座標含有非數值")
    tt = np.linspace(0, max(t[-1] for _, t, _ in obs if len(t)) + tail, n + 1)
    h = tt[1]
    r = Fit()
    r.model, r.tt, r.h, r.crossing = model, tt, h, {}
    V = np.tile([0.0, -38.0, 0.0], (n + 1, 1))          # 起始猜測：水平直飛
    a, depth, dt = None, [np.ones(len(t)) for _, t, _ in obs], 0.0
    r.res = [np.zeros((len(t), 2)) for _, t, _ in obs]  # 影像殘差 u - u0
    for it in range(1, maxit + 1):
        if model == "physics":
            r.F = aero_terms(V, K)
            r.J = [cumtrap(F, h) for F in r.F]          # 速度項
            r.I = [cumtrap(J, h) for J in r.J]          # 位置項
        else:
            E = np.eye(3)
            r.J = [np.outer(tt, E[k]) for k in range(3)]
            r.I = [np.outer(tt**2 / 2, E[k]) for k in range(3)]
        free = sync and it > 3                          # 先求出大致球路，再放開時間差
        Z, y, parts = [], [], []
        for c, (cam, t, uv) in enumerate(obs):
            B, base = basis(r, t + (dt if c else 0))
            if free:                                    # 時間差的係數就是球的速度
                v = at_nodes(r, V, t + dt) if c else np.zeros((len(t), 3))
                B = np.concatenate([B, v[:, :, None]], 2)
            q = np.einsum("ij,njk->nik", cam.R, B)      # 相機座標：q @ a + b
            b = (base - cam.C) @ cam.R.T
            u = uv - r.res[c]
            for k in (0, 1):                            # (f X - u0 Z) / Z0 = u - u0
                Z.append((cam.f[k] * q[:, k] - u[:, k, None] * q[:, 2]) / depth[c][:, None])
                y.append((u[:, k] * b[:, 2] - cam.f[k] * b[:, k]) / depth[c] + r.res[c][:, k])
            parts.append((cam, q, b))
        old = a
        a, r.H, r.L, r.s = lsq(np.concatenate(Z), np.concatenate(y))
        P = [q @ a + b for _, q, b in parts]
        depth = [p[:, 2] for p in P]
        if any(np.any(d <= 0.1) for d in depth):
            raise ValueError("無法決定球的深度，請確認兩部攝影機位置不同且設定正確")
        r.res = [uv - p[:, :2] / p[:, 2:] * cam.f for (cam, _, uv), p in zip(obs, P)]
        V = velocity(r, a)
        if free:
            dt += a[9]
            if abs(dt) > 0.1:
                raise ValueError("時間差求解發散，請先把兩段影片對齊到一格以內")
        if it > (4 if sync else 1) and np.max(abs(a[:9] - old[:9]) / np.maximum(1, abs(a[:9]))) < tol:
            break
    else:
        raise ValueError("迭代未收斂")
    e = sum((q * q).sum() for q in r.res)
    r.a, r.it, r.dt, r.m = a[:9], it, dt, m
    r.rms = math.sqrt(e / m)
    r.sigma = math.sqrt(e / (m - nu))                   # 估計標準誤差（1151028 第 24 頁）
    return r


def basis(r, t):
    # 時間 t 的位置寫成 B @ a + base；節點之間用三次 Hermite 內插，斜率就是速度項（1151202）
    t = np.atleast_1d(t)
    j = np.clip((t / r.h).astype(int), 0, len(r.tt) - 2)
    w = (t / r.h - j)[:, None]
    B = np.zeros((len(t), 3, 9))
    for k in range(3):
        B[:, k, k] = 1
        B[:, k, 3 + k] = t
        B[:, :, 6 + k] = ((1 + 2 * w) * (1 - w)**2 * r.I[k][j] + w * (1 - w)**2 * r.h * r.J[k][j]
                          + w * w * (3 - 2 * w) * r.I[k][j + 1] + w * w * (w - 1) * r.h * r.J[k][j + 1])
    base = np.zeros((len(t), 3))
    if r.model == "physics":
        base[:, 2] = -G * t * t / 2
    return B, base


def at_nodes(r, V, t):
    # 節點之間的速度用線性內插
    return np.stack([np.interp(t, r.tt, V[:, k]) for k in range(3)], 1)


def velocity(r, a):
    V = a[3:6] + sum(a[6 + k] * r.J[k] for k in range(3))
    if r.model == "physics":
        V = V + np.outer(r.tt, [0, 0, -G])
    return V


def position(r, t):
    B, base = basis(r, t)
    return B @ r.a + base


def plate(r, y=Y_MID):
    # 割線法求通過平面 y 的時間（預設本壘板中間），回傳時間、位置、速度
    if y in r.crossing:                                 # 同一平面只算一次
        return r.crossing[y]
    t1 = (r.a[1] - y) / -r.a[4]                         # 以初速估計的時間當起點
    t, _ = secant_root(lambda s: position(r, s)[0, 1] - y, t1, t1 * 1.05)
    if not 0 < t <= r.tt[-1]:
        raise ValueError("球沒有通過本壘板")
    r.crossing[y] = t, position(r, t)[0], at_nodes(r, velocity(r, r.a), [t])[0]
    return r.crossing[y]


def plate_dev(r, w=None, y=Y_MID):
    # 通過點在 (x, z) 方向 w 的標準差；w 省略時回傳 x、z 兩個標準差
    # 解對像素是線性的：共變異 = 標準誤差^2 (Z^T Z)^-1，通過點固定在平面 y 上
    if w is None:
        return [plate_dev(r, q, y) for q in ((1, 0), (0, 1))]
    t, _, v = plate(r, y)
    B = basis(r, t)[0][0]
    D = B - np.outer(v / v[1], B[1])
    g = np.append(w[0] * D[0] + w[1] * D[2], np.zeros(len(r.s) - 9)) / r.s
    return r.sigma * math.sqrt(g @ chol_solve(r.L, g))


def time_dev(r):
    # 時間差的標準差（s）；沒有求時間差時為 0
    if len(r.s) < 10:
        return 0.0
    g = np.append(np.zeros(9), 1 / r.s[9])
    return r.sigma * math.sqrt(g @ chol_solve(r.L, g))


def zone(height):
    # 好球帶半寬、下緣、上緣（m）：身高的 27% 與 53.5%（大聯盟 2026 年電子好球帶）
    return Y_PLATE / 2, 0.27 * height, 0.535 * height


def margin_at(x, z, height, with_dir=False):
    # 壓線量 m = 球半徑 - 球心到好球帶的距離（在帶內為負）；另可傳回最近邊的方向
    w, lo, hi = zone(height)
    dx, dz = abs(x) - w, max(lo - z, z - hi)
    sx, sz = (1 if x > 0 else -1), (1 if z - hi > lo - z else -1)
    if dx > 0 and dz > 0:
        d = math.hypot(dx, dz)
        g = (sx * dx / d, sz * dz / d)
    else:
        d, g = (dx, (sx, 0)) if dx > dz else (dz, (0, sz))
    return (RADIUS - d, g) if with_dir else RADIUS - d


def judge(r, height, y=Y_MID):
    # 以 2 倍標準差判定好球、壞球或無法分辨
    _, X, _ = plate(r, y)
    m, g = margin_at(X[0], X[2], height, True)
    s = plate_dev(r, g, y)
    return m, s, "好球" if m > 2 * s else "壞球" if m < -2 * s else "無法分辨"


def triangulate(cams, uvs):
    # 比較用：同一時刻兩張影像各兩式，三個未知數的線性最小平方
    P = np.zeros((len(uvs[0]), 3))
    for i in range(len(P)):
        Z, y = [], []
        for cam, uv in zip(cams, uvs):
            for k in (0, 1):
                z = cam.f[k] * cam.R[k] - uv[i, k] * cam.R[2]
                Z.append(z)
                y.append(z @ cam.C)
        P[i] = lsq(np.array(Z), np.array(y))[0]
    return P


def fit_triangulate(obs, deg=2, yp=Y_MID):
    # 比較用：兩機都拍到的時刻逐格三角定位，再對三軸各做多項式迴歸
    (c1, t1, u1), (c2, t2, u2) = obs
    i, j = np.nonzero(abs(t1[:, None] - t2) < 1e-9)
    if len(i) < deg + 2:
        raise ValueError("兩機同時拍到的影像太少")
    t, P = t1[i], triangulate([c1, c2], [u1[i], u2[j]])
    c = np.array([polyreg(t, P[:, k], deg) for k in range(3)])
    f = lambda s: c @ (s ** np.arange(deg + 1))
    ts, _ = secant_root(lambda s: f(s)[1] - yp, t[-1], t[-1] * 1.02)
    return ts, f(ts), c
