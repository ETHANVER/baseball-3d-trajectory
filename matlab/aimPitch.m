function T = aimPitch(kmh, c, x0, target, K, yp)
% 修正初速方向，使模擬球路通過量測平面上的目標點
d = [target(1)-x0(1), yp-x0(2), target(2)-x0(3)+0.8];
for k = 1:15
    T = throwBall(d/norm(d)*kmh/3.6, x0, c, K);  p = truthAt(T, truthCross(T, yp));
    ex = target(1)-p(1);  ez = target(2)-p(3);
    if abs(ex) + abs(ez) < 1e-10, break, end
    d = d/d(2)*(yp-x0(2)) + [ex 0 ez];
end
end
