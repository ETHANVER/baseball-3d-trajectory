function [a, H, L, s] = lsqNormal(Z, y)
% 一般線性最小平方 y = Z*a + e，解正規方程 (Z'*Z)*a = Z'*y（講義 1151028 第 26-30 頁）
% 各行先除以自己的長度，避免單位不同造成條件不良
s = sqrt(sum(Z.^2,1));
if any(s == 0), error('pitch:singular','有未知數完全不影響量測值'); end
Zs = Z./s;  H = Zs'*Zs;  L = cholFactor(H);
a = cholSolve(L, Zs'*y)./s';
end
