# 課堂教過的數值方法，全部自己寫；括號內是講義日期與頁次
import math
import numpy as np


def cholesky(A):
    # 丘列斯基分解 A = L L^T（1151014 第 7-8 頁）；A 必須對稱正定
    n = len(A)
    L = np.zeros((n, n))
    for j in range(n):
        d = A[j, j] - L[j, :j] @ L[j, :j]
        if not d > 1e-13 * abs(A[j, j]):      # 樞紐接近零：資料不足以決定所有未知數
            raise ValueError("矩陣不是正定，現有資料無法決定所有未知數")
        L[j, j] = math.sqrt(d)
        L[j + 1:, j] = (A[j + 1:, j] - L[j + 1:, :j] @ L[j, :j]) / L[j, j]
    return L


def chol_solve(L, b):
    # 先向前代入 L d = b，再向後代入 L^T x = d
    n = len(L)
    d = np.zeros(n)
    x = np.zeros(n)
    for i in range(n):
        d[i] = (b[i] - L[i, :i] @ d[:i]) / L[i, i]
    for i in range(n - 1, -1, -1):
        x[i] = (d[i] - L[i + 1:, i] @ x[i + 1:]) / L[i, i]
    return x


def lsq(Z, y):
    # 一般線性最小平方 y = Z a + e，解正規方程 (Z^T Z) a = Z^T y（1151028 第 26-30 頁）
    # 各行先除以自己的長度，避免單位不同造成條件不良
    s = np.sqrt((Z * Z).sum(0))
    if np.any(s == 0):
        raise ValueError("有未知數完全不影響量測值")
    Zs = Z / s
    H = Zs.T @ Zs
    L = cholesky(H)
    return chol_solve(L, Zs.T @ y) / s, H, L, s


def power_cond(H, L, tol=1e-12, maxit=5000):
    # 條件數 cond(Z) = sqrt(最大特徵值 / 最小特徵值)（1151118 第 13 頁）
    # 最大用冪方法，最小用反冪方法（1151014 第 32-35 頁）
    out = []
    for step in (lambda x: H @ x, lambda x: chol_solve(L, x)):
        x = np.arange(1.0, len(H) + 1)
        x /= math.sqrt(x @ x)
        lam = 0.0
        for _ in range(maxit):
            y = step(x)
            new = x @ y
            x = y / math.sqrt(y @ y)
            if abs(new - lam) <= tol * abs(new):
                break
            lam = new
        out.append(new)
    return math.sqrt(out[0] * out[1])


def cumtrap(F, h):
    # 累積梯形法（1151209 第 13-16 頁），F 每列是一個時間點
    I = np.zeros_like(F)
    I[1:] = np.cumsum((F[1:] + F[:-1]) * (h / 2), axis=0)
    return I


def secant_root(f, x0, x1, tol=1e-12, maxit=50):
    # 割線法（1151007 第 19-22 頁）
    f0, f1 = f(x0), f(x1)
    for k in range(1, maxit + 1):
        if f1 == f0:
            break
        x0, x1, f0 = x1, x1 - f1 * (x1 - x0) / (f1 - f0), f1
        f1 = f(x1)
        if abs(x1 - x0) < tol:
            break
    return x1, k


def golden_min(f, lo, hi, tol):
    # 黃金分割搜尋（1151007 第 30-34 頁）
    r = (math.sqrt(5) - 1) / 2
    x1, x2 = lo + r * (hi - lo), hi - r * (hi - lo)
    f1, f2 = f(x1), f(x2)
    k = 0
    while hi - lo > tol:
        k += 1
        if f1 < f2:
            lo, x2, f2 = x2, x1, f1
            x1 = lo + r * (hi - lo)
            f1 = f(x1)
        else:
            hi, x1, f1 = x1, x2, f2
            x2 = hi - r * (hi - lo)
            f2 = f(x2)
    x = (lo + hi) / 2
    return x, f(x), k


def polyreg(t, y, deg):
    # 多項式迴歸（1151028 第 22-24 頁），係數由常數項排起
    return lsq(np.vander(t, deg + 1, increasing=True), y)[0]
