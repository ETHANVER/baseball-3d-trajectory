function I = cumTrap(F, h)
% 累積梯形法（講義 1151209 第 13-16 頁），F 每列是一個時間點
I = [zeros(1,size(F,2)); cumsum((F(2:end,:) + F(1:end-1,:))*(h/2), 1)];
end
