# 只用來產生「已知真值」的模擬球路，不是求解方法（四階 Runge-Kutta）
# 加速度公式以純量另外寫一次，和求解程式的寫法互相獨立
import math
import numpy as np
from pitch import G


def rk4(acc, x, v, h, n):
    x, v = [float(q) for q in x], [float(q) for q in v]
    X, V, I = [x], [v], range(3)
    for _ in range(n):
        k1 = acc(v)
        k2 = acc([v[i] + h / 2 * k1[i] for i in I])
        k3 = acc([v[i] + h / 2 * k2[i] for i in I])
        k4 = acc([v[i] + h * k3[i] for i in I])
        x = [x[i] + h * v[i] + h * h / 6 * (k1[i] + k2[i] + k3[i]) for i in I]
        v = [v[i] + h / 6 * (k1[i] + 2 * k2[i] + 2 * k3[i] + k4[i]) for i in I]
        X.append(x)
        V.append(v)
    return np.array(X), np.array(V)


def spin_acc(cd, cl, axis, K):
    # 重力、阻力與馬格努斯力，轉軸在空間中固定；求解時假設係數固定，兩者差多少見設定誤差的結果
    q = math.sqrt(sum(a * a for a in axis))
    a, b, c = (z / q for z in axis)

    def f(v):
        vx, vy, vz = v
        s = K * math.sqrt(vx * vx + vy * vy + vz * vz)
        return [s * (-cd * vx + cl * (b * vz - c * vy)), s * (-cd * vy + cl * (c * vx - a * vz)), s * (-cd * vz + cl * (a * vy - b * vx)) - G]
    return f


def sample(X, V, h, t):
    # 節點之間用三次 Hermite 內插取值
    t = np.atleast_1d(t)
    j = np.clip((t / h).astype(int), 0, len(X) - 2)
    s = (t / h - j)[:, None]
    return ((1 + 2 * s) * (1 - s)**2 * X[j] + s * (1 - s)**2 * h * V[j]
            + s * s * (3 - 2 * s) * X[j + 1] + s * s * (s - 1) * h * V[j + 1])


def cross_plate(X, V, h, y):
    # 真值通過 y 的時間與位置（二分法，區間已知；內插式同 sample，只算 y 分量）
    j = int(np.argmax(X[:, 1] <= y))
    if j == 0:
        raise ValueError("球沒有通過本壘板，請調整球速或目標")
    p0, p1, v0, v1 = (float(q) for q in (X[j - 1, 1], X[j, 1], h * V[j - 1, 1], h * V[j, 1]))
    lo, hi = 0.0, 1.0
    for _ in range(55):
        s = (lo + hi) / 2
        q = (1 + 2 * s) * (1 - s)**2 * p0 + s * (1 - s)**2 * v0 + s * s * (3 - 2 * s) * p1 + s * s * (s - 1) * v1
        lo, hi = (s, hi) if q > y else (lo, s)
    t = (j - 1 + hi) * h
    return t, sample(X, V, h, t)[0]
