function obs = observe(T, cams, fps, px, dt, miss, seed)
% 從出手到球通過本壘板尖端（y = 0）的影像座標
% px 雜訊標準差（像素）、dt 第二部攝影機的時鐘差（秒）、miss 遺失比例
tEnd = truthCross(T, 0);  U = lcgRand(seed, 2*(floor(tEnd*fps)+1)*5);  n = 0;
for k = numel(cams):-1:1, obs(k) = struct('cam', cams(k), 't', [], 'uv', zeros(0,2)); end
for k = 1:numel(cams)
    t = (0:floor(tEnd*fps))'/fps;  s = t + (k > 1)*dt;
    ok = s >= 0 & s <= tEnd;  t = t(ok);  s = s(ok);
    [uv, z] = projectPoint(cams(k), truthAt(T, s));
    ok = abs(uv(:,1)) <= cams(k).size(1)/2 & abs(uv(:,2)) <= cams(k).size(2)/2 & z > 0.1;
    w = 4 + (miss > 0);  q = reshape(U(n+1:n+w*numel(t)), w, [])';  n = n + w*numel(t);   % 每個影像點依序取用
    if miss > 0, ok = ok & q(:,1) >= miss;  q(:,1) = []; end
    uv = uv + px*[sqrt(-2*log(q(:,1))).*cos(2*pi*q(:,2)), sqrt(-2*log(q(:,3))).*cos(2*pi*q(:,4))];   % Box-Muller 常態轉換
    obs(k).t = t(ok);  obs(k).uv = uv(ok,:);
end
end
