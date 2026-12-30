function F = aeroTerms(V, K)
% 阻力、側向、升力三個係數各自對應的加速度，每項大小為 K*速率平方；F{k} 每列一個時間點
s = sqrt(sum(V.^2,2));  u = V./s;
side = [-u(:,2) u(:,1) zeros(size(s))];  side = side./sqrt(sum(side.^2,2));
up = cross(u, side, 2);  w = K*s.^2;
F = {-w.*u, w.*side, w.*up};
end
