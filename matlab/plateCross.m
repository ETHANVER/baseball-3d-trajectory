function [t, X, v] = plateCross(r, yp)
% 割線法求通過平面 y = yp 的時間、位置與速度，預設為本壘板中間
if nargin < 2, yp = 0.4318/2; end
t1 = (r.a(2)-yp)/-r.a(5);
t = secantRoot(@(s) [0 1 0]*pathPosition(r,s)' - yp, t1, 1.05*t1);
if ~(t > 0 && t <= r.tt(end)), error('pitch:miss','球沒有通過本壘板'); end
X = pathPosition(r, t);  v = interp1(r.tt, pathVelocity(r, r.a), t);
end
