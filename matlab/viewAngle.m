function d = viewAngle(c1, c2)
% 從球路中點看兩部攝影機的水平夾角（度）
M = [0 8.5];  a = c1.C(1:2) - M;  b = c2.C(1:2) - M;
d = abs(atan2(a(2),a(1)) - atan2(b(2),b(1)))*180/pi;
if d > 180, d = 360 - d; end
end
