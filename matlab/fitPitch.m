function r = fitPitch(obs, K, model, sync)
% 由兩部攝影機的影像座標求棒球軌跡
% obs：結構陣列，欄位 cam、t（秒）、uv（像素，每列一點）
% 未知數 a = [x0 y0 z0 vx vy vz c1 c2 c3]，c 為阻力、側向、升力係數（等加速度模型時為三軸加速度）
%   r(t) = r0 + v0*t - g*t^2/2 + c1*I1(t) + c2*I2(t) + c3*I3(t)
% I 由前一次的速度以梯形法積分兩次得到
% 投影式 u = f*X/Z 在前一次的球路附近取泰勒一階（講義 1150930 第 19-21 頁）：(f*X - u0*Z)/Z0 = u - u0
% u0、Z0 為前一次的投影點與深度（第一次用量測值 u 與 1 代替），對 a 為線性，每次解一個線性最小平方
% sync = true 時多求一個未知數：第二部攝影機的時間差（泰勒一階展開）
if nargin < 3, model = 'physics'; end
if nargin < 4, sync = false; end
n = 200;  tail = 0.5;  tol = 1e-9;  nu = 9 + sync;
m = 2*sum(arrayfun(@(o) numel(o.t), obs));
if m < nu + 1, error('pitch:few','影像點太少，至少需要 5 個點'); end
if ~all(isfinite(vertcat(obs.uv)),'all'), error('pitch:nan','影像座標含有非數值'); end
r.model = model;  r.g = 9.81;  r.res = arrayfun(@(o) zeros(numel(o.t),2), obs, 'UniformOutput', false);
last = arrayfun(@(o) max([0; o.t(:)]), obs);
r.tt = linspace(0, max(last) + tail, n+1)';  r.h = r.tt(2);
V = repmat([0 -38 0], n+1, 1);                 % 起始猜測：水平直飛
a = [];  dt = 0;  hist = nan(60,2);  depth = arrayfun(@(o) ones(numel(o.t),1), obs, 'UniformOutput', false);
for it = 1:60
    if strcmp(model,'physics')
        F = aeroTerms(V, K);
    else
        F = {repmat([1 0 0],n+1,1), repmat([0 1 0],n+1,1), repmat([0 0 1],n+1,1)};
    end
    for k = 1:3, r.J{k} = cumTrap(F{k}, r.h);  r.I{k} = cumTrap(r.J{k}, r.h); end
    freeDt = sync && it > 3;                   % 先求出大致球路，再放開時間差
    Z = [];  y = [];  part = cell(1,numel(obs));
    for c = 1:numel(obs)
        o = obs(c);  t = o.t(:) + (c > 1)*dt;  N = numel(t);
        [B, base] = pathBasis(r, t);
        if freeDt
            G = zeros(3,1,N);
            if c > 1, G = reshape(interp1(r.tt, V, min(max(t,0),r.tt(end)))', 3, 1, N); end
            B = cat(2, B, G);
        end
        q = pagemtimes(o.cam.R, B);  b = (base - o.cam.C)*o.cam.R';
        q3 = reshape(q(3,:,:), [], N)';  w = r.res{c};  u = o.uv - w;
        for k = 1:2
            Z = [Z; (o.cam.f(k)*reshape(q(k,:,:),[],N)' - u(:,k).*q3)./depth{c}]; %#ok<AGROW>
            y = [y; (u(:,k).*b(:,3) - o.cam.f(k)*b(:,k))./depth{c} + w(:,k)]; %#ok<AGROW>
        end
        part{c} = {q, b};
    end
    old = a;  [a, r.H, r.L, r.s] = lsqNormal(Z, y);  e = [];
    for c = 1:numel(obs)
        q = part{c}{1};  p = reshape(pagemtimes(q, a), 3, [])' + part{c}{2};
        if any(p(:,3) <= 0.1)
            error('pitch:depth','無法決定球的深度，請確認兩部攝影機位置不同且設定正確');
        end
        depth{c} = p(:,3);  r.res{c} = obs(c).uv - p(:,1:2)./p(:,3).*obs(c).cam.f;  e = [e; r.res{c}(:)]; %#ok<AGROW>
    end
    V = pathVelocity(r, a);
    if numel(a) == 10
        dt = dt + a(10);
        if abs(dt) > 0.1, error('pitch:sync','時間差求解發散，請先把兩段影片對齊到一格以內'); end
    end
    if it > 1, hist(it,1) = max(abs(a(1:9)-old(1:9))./max(1,abs(a(1:9)))); end   % 係數的最大相對變化
    hist(it,2) = sqrt(e'*e/m);                                                    % 影像殘差的均方根
    if it > 1 + 3*sync && hist(it,1) < tol, break, end
    if it == 60, error('pitch:diverge','迭代未收斂'); end
end
r.a = a(1:9);  r.it = it;  r.dt = dt;  r.m = m;  r.hist = hist(1:it,:);  r.Z = Z;  r.y = y;
r.rms = sqrt(e'*e/m);  r.sigma = sqrt(e'*e/(m-nu));   % 估計標準誤差（講義 1151028 第 24 頁）
r.cond = powerCond(r.H, r.L);
end
