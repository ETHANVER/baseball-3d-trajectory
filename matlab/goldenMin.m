function [x, k] = goldenMin(f, lo, hi, tol)
% 黃金分割求最小值（講義 1151007 第 30-34 頁）
r = (sqrt(5)-1)/2;  x1 = lo + r*(hi-lo);  x2 = hi - r*(hi-lo);  f1 = f(x1);  f2 = f(x2);  k = 0;
while hi - lo > tol
    k = k + 1;
    if f1 < f2, lo = x2;  x2 = x1;  f2 = f1;  x1 = lo + r*(hi-lo);  f1 = f(x1);
    else,       hi = x1;  x1 = x2;  f1 = f2;  x2 = hi - r*(hi-lo);  f2 = f(x2);
    end
end
x = (lo + hi)/2;
end
