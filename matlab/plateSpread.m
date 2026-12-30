function s = plateSpread(p, T)
% 給定機位、張數與雜訊大小，預測進壘點標準差（水平與垂直合成，cm）；用無雜訊影像求解，再由誤差傳遞算出
r = fitPitch(observe(T, p.cam, p.fps, 0, 0, 0, 1), 0.5*1.19*pi*0.0366^2/0.145);
r.sigma = p.px;
s = 100*hypot(plateDev(r, [1 0], p.yp), plateDev(r, [0 1], p.yp));
end
