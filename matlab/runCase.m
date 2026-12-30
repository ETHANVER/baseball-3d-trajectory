function r = runCase(p, obs)
% 一次計算：模擬影像 → 求解 → 進壘點、標準差、判定與兩種對照方法
% 有給 obs 時改用給定的影像點（例如從影片找到的球心）
K = 0.5*1.19*pi*0.0366^2/0.145;                 % 氣動加速度 = K*係數*速率平方（空氣密度、球半徑、球重）
r.K = K;  r.T = aimPitch(p.kmh, p.c, p.x0, p.target, K, p.yp);
r.trueT = truthCross(r.T, p.yp);  r.trueX = truthAt(r.T, r.trueT);
if nargin < 2, obs = observe(r.T, p.cam, p.fps, p.px, p.dt/1000, p.miss/100, p.seed); end
r.obs = obs;
r.fit = fitPitch(r.obs, K, 'physics', p.sync);
[r.t, r.X, r.v] = plateCross(r.fit, p.yp);
r.sd = [plateDev(r.fit, [1 0], p.yp) plateDev(r.fit, [0 1], p.yp)];
r.dtSd = timeDev(r.fit);
[r.m, r.dir] = zoneMargin(r.X(1), r.X(3), p.height);  r.s = plateDev(r.fit, r.dir, p.yp);
r.call = (r.m > 2*r.s) - (r.m < -2*r.s);        % 1 好球、-1 壞球、0 誤差內無法分辨
r.lin = nan(1,3);  r.tri = nan(1,3);            % 對照方法解不出來時不影響主要結果
try [~, r.lin] = plateCross(fitPitch(r.obs, K, 'const'), p.yp); catch, end
try r.tri = fitTriangulate(r.obs, 2, p.yp); catch, end
end
