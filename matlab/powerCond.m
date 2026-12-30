function c = powerCond(H, L)
% 條件數 = sqrt(最大特徵值/最小特徵值)（講義 1151118 第 13 頁）
% 最大用冪方法，最小用反冪方法（講義 1151014 第 32-35 頁）
c = sqrt(biggest(@(x) H*x, size(H,1))*biggest(@(x) cholSolve(L,x), size(H,1)));
end

function lam = biggest(step, n)
x = (1:n)';  x = x/sqrt(x'*x);  old = 0;
for k = 1:5000
    y = step(x);  lam = x'*y;  x = y/sqrt(y'*y);
    if abs(lam-old) <= 1e-12*abs(lam), break, end
    old = lam;
end
end
