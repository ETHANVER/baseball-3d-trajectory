function kap = calibrateBall(uv, cam, X)
% 由已知位置的球求校正係數：球心偏移與球在影像上的半徑成正比，水平、垂直各取所有位置的中位數
% uv 為找到的球心（像素），X 為球的實際位置（m）
ok = all(isfinite(uv), 2);
e = uv(ok,:) - projectPoint(cam, X(ok,:));
kap = median(e./ballRadius(cam, X(ok,:)), 1);
end
