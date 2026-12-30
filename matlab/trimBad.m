function [obs, n] = trimBad(obs, p)
% 剔除殘差超過標準誤差 4 倍的影像點（例如球飛過白線或球桶前面），重解到沒有為止；n 為剔除的點數
K = 0.5*1.19*pi*0.0366^2/0.145;  n = 0;
for i = 1:10
    f = fitPitch(obs, K, 'physics', p.sync);  bad = 0;
    for k = 1:numel(obs)
        ok = max(abs(f.res{k}), [], 2) <= 4*f.sigma;  bad = bad + nnz(~ok);
        obs(k).t = obs(k).t(ok);  obs(k).uv = obs(k).uv(ok,:);
    end
    n = n + bad;
    if ~bad, break, end
end
end
