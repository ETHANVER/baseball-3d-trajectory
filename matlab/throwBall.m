function T = throwBall(v0, x0, c, K)
% 產生已知真值的模擬球路（四階 Runge-Kutta，只用於模擬，不是求解方法）
% 轉軸固定在空間中，出手瞬間的馬格努斯力等於指定的側向與升力分量
h = 4e-3;  m = hypot(c(2), c(3));  u = v0/norm(v0);  ax = [1 0 0];
if m > 0
    side = [-u(2) u(1) 0]/hypot(u(1),u(2));  up = cross(u, side);
    ax = cross(u, c(2)*side + c(3)*up);  ax = ax/norm(ax);
end
acc = @(v) K*sqrt(v*v')*(-c(1)*v + m*[ax(2)*v(3)-ax(3)*v(2), ax(3)*v(1)-ax(1)*v(3), ax(1)*v(2)-ax(2)*v(1)]) - [0 0 9.81];
n = ceil((x0(2)+1.5)/(0.75*abs(v0(2)))/h);
T.h = h;  T.X = zeros(n+1,3);  T.V = T.X;  T.X(1,:) = x0;  T.V(1,:) = v0;  x = x0;  v = v0;
for j = 1:n
    k1 = acc(v);  k2 = acc(v + h/2*k1);  k3 = acc(v + h/2*k2);  k4 = acc(v + h*k3);
    x = x + h*v + h^2/6*(k1 + k2 + k3);  v = v + h/6*(k1 + 2*k2 + 2*k3 + k4);
    T.X(j+1,:) = x;  T.V(j+1,:) = v;
end
end
