function c = polyReg(t, y, deg)
% 多項式迴歸（講義 1151028 第 22-24 頁），係數由常數項排起
c = lsqNormal(t(:).^(0:deg), y(:));
end
