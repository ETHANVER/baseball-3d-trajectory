function s = timeDev(r)
% 時間差的標準差（s）；沒有求時間差時為 0
s = 0;
if numel(r.s) > 9
    g = [zeros(9,1); 1/r.s(10)];  s = r.sigma*sqrt(g'*cholSolve(r.L, g));
end
end
