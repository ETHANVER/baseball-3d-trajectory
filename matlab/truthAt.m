function X = truthAt(T, t)
% 模擬球路在時間 t 的位置（三次 Hermite 內插）
t = t(:);  j = min(max(floor(t/T.h),0), size(T.X,1)-2) + 1;  s = t/T.h - (j-1);
X = (1+2*s).*(1-s).^2.*T.X(j,:) + s.*(1-s).^2*T.h.*T.V(j,:) + s.^2.*(3-2*s).*T.X(j+1,:) + s.^2.*(s-1)*T.h.*T.V(j+1,:);
end
