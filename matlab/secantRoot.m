function [x1, k] = secantRoot(f, x0, x1, tol, maxit)
% 割線法（講義 1151007 第 19-22 頁）
if nargin < 4, tol = 1e-12; end
if nargin < 5, maxit = 50; end
f0 = f(x0);  f1 = f(x1);
for k = 1:maxit
    if f1 == f0, break, end
    x2 = x1 - f1*(x1-x0)/(f1-f0);
    x0 = x1;  f0 = f1;  x1 = x2;  f1 = f(x1);
    if abs(x1-x0) < tol, break, end
end
end
