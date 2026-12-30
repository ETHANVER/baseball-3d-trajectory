// 課堂教過的數值方法，全部自己寫；括號內是講義日期與頁次
#pragma once
#include <cmath>
#include <stdexcept>
#include <vector>
typedef std::vector<double> Vec;
typedef std::vector<Vec> Mat;
typedef std::runtime_error Err;

// 丘列斯基分解 A = L L^T（1151014 第 7-8 頁）；A 必須對稱正定
inline Mat cholesky(const Mat& A) {
    int n = (int)A.size();
    Mat L(n, Vec(n, 0.0));
    for (int j = 0; j < n; j++) {
        double d = A[j][j];
        for (int k = 0; k < j; k++) d -= L[j][k] * L[j][k];
        if (!(d > 1e-13 * std::fabs(A[j][j]))) throw Err("矩陣不是正定，現有資料無法決定所有未知數");
        L[j][j] = std::sqrt(d);
        for (int i = j + 1; i < n; i++) {
            double s = A[i][j];
            for (int k = 0; k < j; k++) s -= L[i][k] * L[j][k];
            L[i][j] = s / L[j][j];
        }
    }
    return L;
}

// 先向前代入 L d = b，再向後代入 L^T x = d
inline Vec cholSolve(const Mat& L, const Vec& b) {
    int n = (int)L.size();
    Vec x(b);
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < i; k++) x[i] -= L[i][k] * x[k];
        x[i] /= L[i][i];
    }
    for (int i = n - 1; i >= 0; i--) {
        for (int k = i + 1; k < n; k++) x[i] -= L[k][i] * x[k];
        x[i] /= L[i][i];
    }
    return x;
}

// 一般線性最小平方 y = Z a + e，解正規方程（1151028 第 26-30 頁）；各行先除以自己的長度
struct Lsq { Vec a, s; Mat H, L; };
inline Lsq lsq(const Mat& Z, const Vec& y) {
    int m = (int)Z.size(), n = (int)Z[0].size();
    Lsq r;
    r.s.assign(n, 0.0);
    r.H.assign(n, Vec(n, 0.0));
    Vec g(n, 0.0);
    for (int i = 0; i < m; i++)
        for (int j = 0; j < n; j++) r.s[j] += Z[i][j] * Z[i][j];
    for (int j = 0; j < n; j++) {
        if (r.s[j] == 0) throw Err("有未知數完全不影響量測值");
        r.s[j] = std::sqrt(r.s[j]);
    }
    for (int i = 0; i < m; i++)
        for (int j = 0; j < n; j++) {
            double q = Z[i][j] / r.s[j];
            g[j] += q * y[i];
            for (int k = 0; k <= j; k++) r.H[j][k] += q * Z[i][k] / r.s[k];
        }
    for (int j = 0; j < n; j++)
        for (int k = 0; k < j; k++) r.H[k][j] = r.H[j][k];
    r.L = cholesky(r.H);
    r.a = cholSolve(r.L, g);
    for (int j = 0; j < n; j++) r.a[j] /= r.s[j];
    return r;
}

// 條件數 cond(Z) = sqrt(最大特徵值 / 最小特徵值)（1151118 第 13 頁）
// 最大用冪方法，最小用反冪方法（1151014 第 32-35 頁）
inline double powerCond(const Mat& H, const Mat& L, double tol = 1e-12, int maxit = 5000) {
    int n = (int)H.size();
    double out[2];
    for (int k = 0; k < 2; k++) {
        Vec x(n), y(n);
        double q = 0, lam = 0, now = 0;
        for (int i = 0; i < n; i++) { x[i] = i + 1.0; q += x[i] * x[i]; }
        for (double& z : x) z /= std::sqrt(q);
        for (int it = 0; it < maxit; it++) {
            if (k) y = cholSolve(L, x);
            else for (int i = 0; i < n; i++) { y[i] = 0; for (int j = 0; j < n; j++) y[i] += H[i][j] * x[j]; }
            now = q = 0;
            for (int i = 0; i < n; i++) { now += x[i] * y[i]; q += y[i] * y[i]; }
            for (int i = 0; i < n; i++) x[i] = y[i] / std::sqrt(q);
            if (std::fabs(now - lam) <= tol * std::fabs(now)) break;
            lam = now;
        }
        out[k] = now;
    }
    return std::sqrt(out[0] * out[1]);
}

// 割線法（1151007 第 19-22 頁）
template <class F> double secantRoot(F f, double x0, double x1, double tol = 1e-12, int maxit = 50) {
    double f0 = f(x0), f1 = f(x1);
    for (int k = 0; k < maxit && f1 != f0; k++) {
        double x = x1 - f1 * (x1 - x0) / (f1 - f0);
        x0 = x1; f0 = f1; x1 = x; f1 = f(x1);
        if (std::fabs(x1 - x0) <= tol * (std::fabs(x1) > 1 ? std::fabs(x1) : 1)) break;
    }
    return x1;
}

// 黃金分割求最小值（1151007 第 30-34 頁）
template <class F> double goldenMin(F f, double lo, double hi, double tol = 1e-3) {
    const double g = (std::sqrt(5.0) - 1) / 2;
    double x1 = lo + g * (hi - lo), x2 = hi - g * (hi - lo), f1 = f(x1), f2 = f(x2);
    while (hi - lo > tol) {
        if (f1 < f2) { lo = x2; x2 = x1; f2 = f1; x1 = lo + g * (hi - lo); f1 = f(x1); }
        else { hi = x1; x1 = x2; f1 = f2; x2 = hi - g * (hi - lo); f2 = f(x2); }
    }
    return (lo + hi) / 2;
}

// 多項式迴歸（1151028 第 22-24 頁）
inline Vec polyreg(const Vec& x, const Vec& y, int deg) {
    Mat Z(x.size(), Vec(deg + 1, 1.0));
    for (size_t i = 0; i < x.size(); i++)
        for (int k = 1; k <= deg; k++) Z[i][k] = Z[i][k - 1] * x[i];
    return lsq(Z, y).a;
}
