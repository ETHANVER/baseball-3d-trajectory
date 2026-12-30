function [c, info] = findBall(D, sg)
% 在背景相減後的影像 D 裡找球心，c = [x y]（像素，第一個像素中心為 0.5），找不到傳回空矩陣
% sg 為背景雜訊的標準差
F = conv2(D, ones(3)/9, 'same');               % 3 x 3 平均，雜訊降為 sg/3
F([1 end],:) = 0;  F(:,[1 end]) = 0;
T = 6*sg/3;                                    % 門檻：平均後雜訊的 6 倍
c = [];  info = struct('n',0, 'snr',0, 'px',[]);
[h, w] = size(F);  left = F > T;  best = 0;  S = [];
while any(left(:))                             % 逐一取出相連的亮點，留下總亮度最大的一塊（至少 4 個像素）
    i0 = find(left, 1);  left(i0) = false;  stack = i0;  part = zeros(0,1);
    while ~isempty(stack)
        j = stack(end);  stack(end) = [];  part(end+1,1) = j; %#ok<AGROW>
        for m = [j-1 j+1 j-h j+h]
            if left(m), left(m) = false;  stack(end+1) = m; end %#ok<AGROW>
        end
    end
    if numel(part) >= 4 && sum(F(part)) > best, best = sum(F(part));  S = part; end
end
if isempty(S), return, end
[y, x] = ind2sub([h w], S);  top = max(F(S));
X = max(1,min(x)-1):min(w,max(x)+1);  Y = max(1,min(y)-1):min(h,max(y)+1);
Q = D(Y,X);  Q(Q <= 2*sg) = 0;  Q = min(Q, 0.6*top);   % 太亮的點設上限，避免高光把重心拉偏
s = sum(Q(:));  if s == 0, return, end
c = [sum(Q*(X'-0.5)) sum((Y-0.5)*Q)]/s;
info = struct('n',numel(S), 'snr',top/(sg/3), 'px',S);
end
