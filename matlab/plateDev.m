function s = plateDev(r, w, yp)
% 通過點在 (x, z) 方向 w 的標準差（m）
% 解對像素是線性的：共變異 = 標準誤差^2 * inv(Z'*Z)，通過點固定在平面 y = yp 上
if nargin < 3, yp = 0.4318/2; end
[t, ~, v] = plateCross(r, yp);  B = pathBasis(r, t);
D = B - (v'/v(2))*B(2,:);
g = w(1)*D(1,:) + w(2)*D(3,:);  g(end+1:numel(r.s)) = 0;  g = g./r.s;
s = r.sigma*sqrt(g*cholSolve(r.L, g'));
end
