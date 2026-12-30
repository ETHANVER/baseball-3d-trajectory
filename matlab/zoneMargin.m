function [m, dir] = zoneMargin(x, z, height)
% 壓線量 m = 球半徑 - 球心到好球帶的距離（在帶內為負）；dir 是最近邊的方向
% 好球帶寬 17 吋，下緣、上緣為身高的 27% 與 53.5%（大聯盟 2026 年電子好球帶）
R = 0.0366;  lo = 0.27*height;  hi = 0.535*height;
dx = abs(x) - 0.4318/2;  dz = max(lo-z, z-hi);
sx = 2*(x > 0) - 1;  sz = 2*(z-hi > lo-z) - 1;
if dx > 0 && dz > 0, d = hypot(dx,dz);  dir = [sx*dx sz*dz]/d;
elseif dx > dz,      d = dx;  dir = [sx 0];
else,                d = dz;  dir = [0 sz];
end
m = R - d;
end
