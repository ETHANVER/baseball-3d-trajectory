function [B, base] = pathBasis(r, t)
% 時間 t 的位置寫成 B*a + base，B 為 3 x 9 x N
% 節點之間用三次 Hermite 內插，斜率就是速度項（講義 1151202）
t = t(:);  N = numel(t);
j = min(max(floor(t/r.h),0), numel(r.tt)-2) + 1;  w = t/r.h - (j-1);
B = zeros(3,9,N);  base = zeros(N,3);
for k = 1:3
    B(k,k,:) = 1;  B(k,3+k,:) = t;
    P = (1+2*w).*(1-w).^2.*r.I{k}(j,:) + w.*(1-w).^2*r.h.*r.J{k}(j,:) ...
      + w.^2.*(3-2*w).*r.I{k}(j+1,:) + w.^2.*(w-1)*r.h.*r.J{k}(j+1,:);
    B(:,6+k,:) = reshape(P',3,1,N);
end
if strcmp(r.model,'physics'), base(:,3) = -r.g*t.^2/2; end
end
