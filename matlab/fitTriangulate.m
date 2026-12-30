function [X, t] = fitTriangulate(obs, deg, yp)
% 比較用：兩機都拍到的時刻逐格三角定位（四式、三個未知數），再對三軸各做多項式迴歸
if nargin < 2, deg = 2; end
if nargin < 3, yp = 0.4318/2; end
[i, j] = find(abs(obs(1).t(:) - obs(2).t(:)') < 1e-9);
if numel(i) < deg + 2, error('pitch:few','兩機同時拍到的影像太少'); end
tt = obs(1).t(i);  P = zeros(numel(i),3);  pick = {i, j};
for n = 1:numel(i)
    Z = [];  y = [];
    for c = 1:2
        cam = obs(c).cam;  uv = obs(c).uv(pick{c}(n),:);
        z = diag(cam.f)*cam.R(1:2,:) - uv'*cam.R(3,:);
        Z = [Z; z];  y = [y; z*cam.C']; %#ok<AGROW>
    end
    P(n,:) = lsqNormal(Z, y)';
end
C = zeros(deg+1,3);
for k = 1:3, C(:,k) = polyReg(tt, P(:,k), deg); end
f = @(s) s.^(0:deg)*C;
t = secantRoot(@(s) f(s)*[0;1;0] - yp, max(tt), 1.02*max(tt));  X = f(t);
end
