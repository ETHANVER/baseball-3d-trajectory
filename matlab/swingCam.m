function cam = swingCam(c1, c2, deg)
% 第二部攝影機繞球路中點移動，與第一部夾 deg 度，並對準球路中點；用於比較機位
M = [0 8.5 1.2];
a = atan2(c1.C(2)-M(2), c1.C(1)-M(1)) + deg*pi/180;  d = hypot(c2.C(1)-M(1), c2.C(2)-M(2));
C = [M(1)+d*cos(a) M(2)+d*sin(a) c2.C(3)];
[yaw, pitch] = aimAngles(C, M);  cam = makeCamera(C, yaw, pitch, c2.f, c2.size);
end
