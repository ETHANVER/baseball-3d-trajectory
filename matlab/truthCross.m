function t = truthCross(T, y)
% 二分法求模擬球路通過平面 y 的時間
j = find(T.X(:,2) <= y, 1);
if isempty(j) || j == 1, error('pitch:miss','球沒有通過本壘板，請調整球速或目標'); end
p0 = T.X(j-1,2);  p1 = T.X(j,2);  v0 = T.h*T.V(j-1,2);  v1 = T.h*T.V(j,2);  lo = 0;  hi = 1;
for k = 1:55
    s = (lo+hi)/2;
    if (1+2*s)*(1-s)^2*p0 + s*(1-s)^2*v0 + s^2*(3-2*s)*p1 + s^2*(s-1)*v1 > y, lo = s; else, hi = s; end
end
t = (j-2+hi)*T.h;
end
