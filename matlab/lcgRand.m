function u = lcgRand(seed, n)
% 最小標準乘同餘亂數；四種語言用同一寫法，種子相同就得到相同影像雜訊
u = zeros(n,1);  s = mod(seed, 2147483646) + 1;
for k = 1:n, s = mod(s*16807, 2147483647);  u(k) = s/2147483647; end
end
